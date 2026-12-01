"""Ticket 4874 (epic 0561): the compositor's model filter and tap (shell/composite/unit_filter.cpp, the units' recogniser
generalised), on the units' stand-in host unit_filter_host.exe with --models (shell/tests/unit_filter_host.cpp: nine model
cells on the immediate and nine on a deferred context per frame; the host also plays the server: the identity set, the
control block's wantBits and setGeneration, and the reader of every tap frame, which checks the records against what it
drew and acks). Design and results: research/05-graphics-composition/city-renderer.md section 10.

Cells (per context): 0 block (cities), 1 single (cities, DrawIndexed, cb0 per draw), 2 instanced (landmarks), 3 skinned
(landmarks), 4 skinned (cities, two instances), 5 instanced not in the set, 6 instanced with another t0 (same buffers and
range: the euro/medit case), 7 instanced without a depth view (the mask's form), 8 the mask pass (pass 1).

Every negative test checks the outputs (cells, records, filterState2, counters, log lines) and the host's exit code.
Run: `python -I -m pytest shell/tests/test_model_filter.py` with C5_SHELL_BUILD set to a build of shell/build.cmd (plain or
asan) and PYTEST_DISABLE_PLUGIN_AUTOLOAD=1. A missing binary fails (no skip).
"""
import hashlib
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import pytest  # noqa: E402

import shellrun  # noqa: E402
from test_unit_filter import KEYS, host_exe, parse  # noqa: E402

CITIES, LANDMARKS = 0x2, 0x4
CAN = 0x1
R_PATH2_REFUSED, R_PATH2_NOT_RUN, R_EXCEPTION, R_NO_DROP, R_MODE_OFF, R_TABLE_REFUSED, R_MARK_FULL, R_NO_HOOKS = range(1, 9)
R_NO_SET, R_TAP_FAILED = 9, 10
CELL_BITS = [CITIES, CITIES, LANDMARKS, LANDMARKS, CITIES, 0, 0, 0, 0]   # the bit under which each cell may be dropped
ALL_P = "P" * 9
UNITS_DROPPED = "D" * 6 + "P" * 6


def cannot(reason):
    return 0x2 | (reason << 8)


def fs2(cities, landmarks):
    return cities | (landmarks << 16)


def expect(bits):
    """The cell string when `bits` are latched (and the record is complete)."""
    return "".join("D" if b & bits else "P" for b in CELL_BITS)


@pytest.fixture(scope="session")
def mtable(tmp_path_factory, hidden_desktop):
    """The test table with the model programs: 0..11 the units' shaders, 12..21 the host's model shaders 14..23."""
    d = tmp_path_factory.mktemp("mfdump")
    p = shellrun.launch([str(host_exe()), "--dump", str(d), "--log", str(d / "dump.log")], hidden_desktop)
    try:
        assert p.wait(60) == 0, shellrun.tail(d / "dump.log", 10)
    finally:
        p.kill()
        p.close()
    dig = [hashlib.sha256((d / ("shader%02d.bin" % i)).read_bytes()).hexdigest() for i in range(24)]
    assert len(set(dig)) == 24, "the host's 24 shaders must be distinct"
    lines = ["%d %s" % (i, dig[i]) for i in range(12)] + ["%d %s" % (12 + j, dig[14 + j]) for j in range(10)]
    t = d / "mtable.txt"
    t.write_text("# test table (4874)\n" + "\n".join(lines) + "\n", encoding="utf-8")
    partial = d / "partial.txt"   # the model part incomplete: refused whole
    partial.write_text("\n".join(lines[:-1]) + "\n", encoding="utf-8")
    return t, partial


class Mf:
    def __init__(self, run, table):
        self.run = run
        self.table = table
        self.code = None
        run.set_ini(**KEYS)

    def go(self, *args, env=None, seconds=90, table=None, expect_code=0, hold=False):
        # ticket 0788: the tests below pin the frame a cell's drops start in, so they run with the one-frame hold of a newly
        # droppable key off (C5_SHELL_MODEL_HOLD=0, the diagnostic switch); the hold's own tests (hold=True) run the product's default
        e = {"VPSHELL_LOG": str(self.run.composite_log), "VPSHELL_SECTION": self.run.section,
             "VPSHELL_UNIT_FILTER_TABLE": str(table or self.table)}
        if not hold:
            e["C5_SHELL_MODEL_HOLD"] = "0"
        e.update(env or {})
        cmd = [str(host_exe()), "--dll", str(self.run.dll), "--log", str(self.run.host_log), "--section", self.run.section,
               "--models", *args]
        p = shellrun.launch(cmd, self.run.desktop, env=e)
        self.code = p.wait(seconds)
        if self.code is None:
            p.kill()
        p.close()
        assert self.code == expect_code, (self.code, shellrun.tail(self.run.host_log, 12), shellrun.tail(self.run.composite_log, 12))
        return self

    def mframes(self):
        out = []
        for ln in self.run.log_lines("host"):
            m = re.search(r"\] M (\d+) imm=(\w+) def=(\w+) fs2=0x([0-9A-F]+) dc=(\d+) dl=(\d+) pc=(\d+) pl=(\d+) seq=(\d+) nd=(\d+) "
                          r"ndrop=(\d+) check=(.*)$", ln)
            if m:
                out.append(dict(f=int(m.group(1)), imm=m.group(2), def_=m.group(3), fs2=int(m.group(4), 16), dc=int(m.group(5)),
                                dl=int(m.group(6)), pc=int(m.group(7)), pl=int(m.group(8)), seq=int(m.group(9)), nd=int(m.group(10)),
                                ndrop=int(m.group(11)), check=m.group(12).strip()))
        return out

    def uframes(self):
        out = []
        for ln in self.run.log_lines("host"):
            m = re.search(r"\] F (\d+) imm=(\w+) def=(\w+) latched=(\d+) .* fstate=0x([0-9A-F]+)", ln)
            if m:
                out.append(dict(f=int(m.group(1)), imm=m.group(2), def_=m.group(3), latched=int(m.group(4)), fstate=int(m.group(5), 16)))
        return out

    def lines(self):
        return self.run.log_lines("composite")

    def mtotals(self):
        # ticket 0876 step 2: only whole lines (" progs " ends each): at the host's exit the log writer may be ended in the
        # middle of the last one ("the log's lock was held by an ended thread", shell/composite/log_queue.h, 2026-11-29)
        t = [ln for ln in self.lines() if "modelfilter totals:" in ln and " progs " in ln]
        assert t, "no 'modelfilter totals:' line; composite log tail: %s" % shellrun.tail(self.run.composite_log, 12)
        return parse(t[-1])


@pytest.fixture
def mf(tmp_path, hidden_desktop, built, request, mtable):
    r = shellrun.Run(tmp_path / "run", hidden_desktop, "mf" + request.node.name[-18:].replace("[", "_").replace("]", ""))
    m = Mf(r, mtable[0])
    yield m
    r.stop()


def warmup_ok(cells, bits):
    """Before every copy covers its draw: a latched cell may still pass, an unlatched one never drops."""
    return all(c == "P" or (c == "D" and CELL_BITS[i] & bits) for i, c in enumerate(cells))


def check_drops(fr, bits, first, imm=True, deferred=True):
    """From frame `first` on, the cells latched under `bits` are dropped (and every record checked). Before it the copies
    warm up (the skinned palette's high-water mark is known one frame after the slot-1 ids: its cells drop a frame later):
    a latched cell may pass, nothing else drops, and every frame's records still check."""
    assert fr, "no M lines"
    for x in fr:
        for on, got in ((imm, x["imm"]), (deferred, x["def_"])):
            if not on:
                continue
            if x["f"] >= first:
                assert got == expect(bits), (x, expect(bits))
            else:
                assert warmup_ok(got, bits), x
        if x["seq"] and bits:
            assert x["check"] == "ok", x


# ---------------------------------------------------------------------------------------------------------------------
# The drop rule per class and bit, the tap's records (path 1: the host's shaders created after the hooks)
# ---------------------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize("word", [CITIES, LANDMARKS, CITIES | LANDMARKS])
def test_each_bit_drops_its_classes(mf, word):
    """Latched from frame 0's Present: the tap starts in frame 1 (the draws mark the buffers it copies), the copies exist
    from frame 2's Unmaps, so the drops start in frame 2, on both contexts; every frame's records equal what was drawn."""
    mf.go("--frames", "8", "--word", "0:%d" % word)
    fr = mf.mframes()
    assert [x["f"] for x in fr] == list(range(8))
    check_drops(fr, word, 3)
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[1:]), [(x["f"], hex(x["fs2"])) for x in fr]
    last = fr[-1]
    # the mode block's counts equal the dropped cells read back, per bit
    n_c = sum(1 for x in fr for cells in (x["imm"], x["def_"]) for i, ch in enumerate(cells) if ch == "D" and CELL_BITS[i] == CITIES)
    n_l = sum(1 for x in fr for cells in (x["imm"], x["def_"]) for i, ch in enumerate(cells) if ch == "D" and CELL_BITS[i] == LANDMARKS)
    assert (last["dc"], last["dl"]) == (n_c, n_l), last
    # passed while latched: cells 5, 6 (not in the set) when landmarks are latched; cell 7 has no depth view; frame 1's
    # draws had no copy yet
    t = mf.mtotals()
    assert t["off"] == 0 and t["tapped"] > 0 and t["mismatch"] == 0 and t["place_miss"] == 0, t
    if word & LANDMARKS:
        assert t["not_in_set"] > 0 and t["no_dsv"] > 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]
    # the units' cells are untouched by the model bits
    assert all(x["imm"] == "P" * 12 and x["def_"] == "P" * 12 for x in mf.uframes())


def test_models_and_units_together(mf):
    mf.go("--frames", "6", "--word", "0:7")
    fr = mf.mframes()
    check_drops(fr, CITIES | LANDMARKS, 3)
    uf = mf.uframes()
    assert all(x["imm"] == UNITS_DROPPED and x["def_"] == UNITS_DROPPED for x in uf if x["f"] >= 1), uf
    assert all(x["fstate"] == 0x1 for x in uf[1:]), uf


def test_word_cleared_stops_the_drops(mf):
    mf.go("--frames", "9", "--word", "0:6", "--word", "5:0:mid")
    fr = mf.mframes()
    for x in fr:
        if x["f"] == 2:
            assert warmup_ok(x["imm"], 6) and warmup_ok(x["def_"], 6), x
            continue
        want = expect(6) if 3 <= x["f"] <= 5 else ALL_P
        assert x["imm"] == want and x["def_"] == want, x


def test_deferred_list_recorded_before_the_maps(mf):
    """The deferred list is recorded before the immediate context's Maps of the frame: its records read the immediate
    copies at its ExecuteCommandList, so they hold this frame's contents (the reader checks them)."""
    mf.go("--frames", "8", "--word", "0:6", "--defer-early")
    fr = mf.mframes()
    # frame 1: the deferred draws, recorded first, mark the buffers, so the immediate Maps of frame 1 are copied and the
    # immediate cells drop at once; the deferred ones find a copy from frame 2 on
    check_drops(fr, 6, 2, deferred=False)
    check_drops(fr, 6, 3, imm=False)


def test_want_bits_tap_without_drops(mf):
    """wantBits without the mode bit: the server's classes are tapped (passed records), nothing is dropped."""
    mf.go("--frames", "6", "--want", "6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert any(x["nd"] > 0 for x in fr) and all(x["ndrop"] == 0 and x["check"] == "ok" for x in fr if x["seq"]), fr


def test_tap_passed_test_key(mf):
    mf.run.set_ini(model_tap_passed="1")
    mf.go("--frames", "5")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr) and any(x["nd"] >= 10 for x in fr), fr
    assert any("model_tap_passed=1 - TEST ONLY" in ln for ln in mf.lines())


def test_budget_passes_what_does_not_fit(mf):
    """A slot of 256 KB (budget half of it) and a block cell of 4,000 instances (256,000 bytes): the block cell passes
    (budget), every other cell is still dropped with a complete record."""
    mf.run.set_ini(model_tap_slot_kb="256")
    mf.go("--frames", "6", "--word", "0:6", "--minst", "4000")
    fr = mf.mframes()
    want = "P" + expect(6)[1:]
    assert all(x["imm"] == want and x["def_"] == want and x["check"] == "ok" for x in fr if x["f"] >= 3), fr
    t = mf.mtotals()
    assert t["budget"] > 0 and t["budget_fail"] > 0, t


# ---------------------------------------------------------------------------------------------------------------------
# The identity set: refusals, each with nothing dropped and filterState2 "no identity set"
# ---------------------------------------------------------------------------------------------------------------------
@pytest.mark.parametrize("kind,name", [("none", None), ("torn", "torn"), ("badhash", "hash"), ("badmagic", "magic"),
                                       ("pidother", "another server"), ("badversion", "version"), ("bounds", "bounds"),
                                       ("gen", "generation")])
def test_identity_set_refused(mf, kind, name):
    mf.go("--frames", "6", "--word", "0:6", "--mset", kind)
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P and x["ndrop"] == 0 for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_NO_SET), cannot(R_NO_SET)) for x in fr[1:]), [hex(x["fs2"]) for x in fr]
    loud = [ln for ln in mf.lines() if "model_filter: LOUD" in ln]
    assert len(loud) == 2 and all("no identity set of this server" in ln for ln in loud), loud
    if name:
        assert any(re.search(r"model_filter: identity set generation 1 of server \d+: %s" % re.escape(name), ln) for ln in mf.lines()), \
            [ln for ln in mf.lines() if "identity set" in ln]
    t = mf.mtotals()
    assert t["set_keys"] == 0 and t["dropped_cities"] == 0 and t["dropped_landmarks"] == 0, t


def test_set_all_test_key(mf):
    """model_filter_set=all (TEST ONLY, for the live P5 check without a server): every fully hashed key counts as in the
    set under its class's bit (skinned: landmarks); only the depth-view and the pass rules still pass draws."""
    mf.go("--frames", "6", "--word", "0:6", "--mset", "none", env={"VPSHELL_MODEL_FILTER_SET": "all"})
    fr = mf.mframes()
    assert all(x["imm"] == "DDDDDDDPP" and x["def_"] == "DDDDDDDPP" for x in fr if x["f"] >= 3), fr
    assert all(x["fs2"] == fs2(CAN, CAN) for x in fr[1:]), [hex(x["fs2"]) for x in fr]
    assert any("model_filter_set=all - TEST ONLY" in ln and "LOUD" in ln for ln in mf.lines())


def test_read_back_of_parts_created_before_the_hooks(mf):
    """--early: the meshes and textures exist before the composite is loaded (not in its creation table). The first draws
    pass (uh_*_miss), each part is read back once (staging copy, a later Present's map), hashed as at creation, and the
    draws drop from then on with complete records."""
    mf.go("--frames", "10", "--word", "0:6", "--early")
    fr = mf.mframes()
    assert fr[1]["imm"] == ALL_P, fr[1]
    assert all(x["imm"] == expect(6) and x["def_"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 6), fr
    t = mf.mtotals()
    assert t["uh_ib_miss"] > 0 and t["uh_vb_miss"] > 0 and t["uh_tex_miss"] > 0, t
    # six index buffers, six vertex buffers, t0 (two), t1, t2-t4: 18 read back, none failed
    assert t["rb_hashed"] == 18 and t["rb_failed"] == 0 and t["rb_pending"] == 0, t


def test_a_later_write_clears_the_identity(mf):
    """UpdateSubresource into t0 after its hash: its identity is cleared (counted, never read back again), so every cell
    that binds it passes from that frame on; cell 6 (the other t0, not in the set) passes anyway."""
    mf.go("--frames", "9", "--word", "0:6", "--write-at", "5")
    fr = mf.mframes()
    assert all(x["imm"] == expect(6) for x in fr if 3 <= x["f"] <= 4), fr
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr if x["f"] >= 5), fr
    t = mf.mtotals()
    assert t["write_cleared"] >= 1 and t["uh_tex_noid"] > 0 and t["rb_new"] == 0, t


def test_identity_set_late(mf):
    """The set published at frame 4: no drops before (filterState2 no set while latched), drops after."""
    mf.go("--frames", "9", "--word", "0:6", "--set-at", "4")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr if x["f"] <= 4), fr
    assert all(x["imm"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 6), fr
    assert fr[2]["fs2"] == fs2(cannot(R_NO_SET), cannot(R_NO_SET)) and fr[-1]["fs2"] == fs2(CAN, CAN), [hex(x["fs2"]) for x in fr]


# ---------------------------------------------------------------------------------------------------------------------
# Keys, kill switch, faults
# ---------------------------------------------------------------------------------------------------------------------
def test_model_filter_off(mf):
    mf.run.set_ini(model_filter="off")
    mf.go("--frames", "5", "--word", "0:6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_MODE_OFF), cannot(R_MODE_OFF)) for x in fr), [hex(x["fs2"]) for x in fr]
    assert any("model_filter=off - TEST ONLY" in ln for ln in mf.lines())
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln]


def test_model_filter_on(mf):
    mf.run.set_ini(model_filter="on")
    mf.go("--frames", "6")
    fr = mf.mframes()
    check_drops(fr, 6, 2)   # the bits are taken as set from the host's first Present: the tap runs in frame 0
    assert any("model_filter=on - TEST ONLY" in ln for ln in mf.lines())


@pytest.mark.parametrize("key,value,text", [("model_filter", "sometimes", "CONFIG ERROR model_filter='sometimes'"),
                                            ("model_tap_slot_kb", "100", "CONFIG ERROR model_tap_slot_kb='100'"),
                                            ("model_tap_slot_kb", "300", "CONFIG ERROR model_tap_slot_kb='300'"),
                                            ("model_map_cache", "2", "CONFIG ERROR model_map_cache='2'"),
                                            ("model_publish_async", "2", "CONFIG ERROR model_publish_async='2'"),
                                            ("model_merge_async", "2", "CONFIG ERROR model_merge_async='2'")])
def test_bad_key_values(mf, key, value, text):
    mf.run.set_ini(**{key: value})
    mf.go("--frames", "5", "--word", "0:6")
    assert any(text in ln for ln in mf.lines()), [ln for ln in mf.lines() if "CONFIG" in ln]
    check_drops(mf.mframes(), 6, 3)   # auto and the default slot


@pytest.mark.parametrize("async_", ["default", "1", "0"])
def test_publication_on_its_worker_or_the_main_thread(mf, async_):
    """Ticket 0876: model_publish_async=1 (the default) writes every frame of the tap on the publication's worker thread,
    0 in the Present hook (the path before it). Both publish one frame per Present with the same drops and records (the
    host reads each frame after VPShell_ModelPublishWait and checks it against what it drew); the counters say which
    thread wrote them, and the ExecuteCommandList hook's placements are timed (place_ms, place_n)."""
    if async_ != "default":
        mf.run.set_ini(model_publish_async=async_)
    mf.go("--frames", "8", "--word", "0:6")
    assert any("publish wait export found" in ln for ln in mf.run.log_lines("host")), shellrun.tail(mf.run.host_log, 12)
    fr = mf.mframes()
    check_drops(fr, 6, 3)
    seqs = [x["seq"] for x in fr if x["seq"]]
    # one new frame per Present once the latch taps (frame 0's Present may have nothing to publish yet)
    assert len(seqs) >= len(fr) - 1 and seqs == list(range(seqs[0], seqs[0] + len(seqs))), [x["seq"] for x in fr]
    assert all(x["check"] == "ok" for x in fr if x["seq"]), fr
    t = mf.mtotals()
    worker = async_ != "0"
    assert t["pub_async"] == (1 if worker else 0), t
    assert t["published"] > 0 and t["pub_kb"] > 0 and float(t["publish_ms"]) > 0, t
    if worker:
        # every frame went to the worker (a stats line written between a hand-off and its write counts it once more)
        assert t["published"] <= t["pub_async_n"] <= t["published"] + 1, t
        assert any("model publication runs on its worker thread" in ln for ln in mf.lines())
    else:
        assert t["pub_async_n"] == 0 and t["pub_join_waits"] == 0, t
        assert any("model_filter: model_publish_async=0" in ln for ln in mf.lines())
    assert t["place_n"] > 0 and "place_ms" in t, t   # the deferred list executed every frame
    assert t["off"] == 0 and t["place_miss"] == 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]


def kframes(m):
    """Ticket 0876 step 2: the host's K lines, frame -> (image hash, bytes, rows, constants, targets) of the tap frame read."""
    out = {}
    for ln in m.run.log_lines("host"):
        k = re.search(r"\] K (\d+) fnv=([0-9a-f]{16}) bytes=(\d+) rows=(\d+) consts=(\d+) targets=(\d+)", ln)
        if k:
            out[int(k.group(1))] = (k.group(2), int(k.group(3)), int(k.group(4)), int(k.group(5)), int(k.group(6)))
    return out


# (model_publish_async, model_merge_async, the expected merge_async counter): the code before 0876, step 1, step 2, its verify
MERGE_ARMS = [("0", None, 0), ("1", "0", 0), ("1", None, 1), ("1", "verify", 2)]


@pytest.mark.parametrize("extra", [(), ("--defer-early",), ("--map-def",)])
def test_merge_on_the_worker_same_frame_bytes(tmp_path, hidden_desktop, built, mtable, extra):
    """Ticket 0876 step 2: with model_merge_async=1 (the default) each ExecuteCommandList only resolves its list's references
    (the shadow copies as they are at that execution) and queues the list; the publication's worker merges the queue into
    the frame with the constants' hash table. Every tap frame's image (its FNV-1a hash over all bytes after the header, its
    size and counts) must be the same, frame by frame, as with the merge on the main thread (model_merge_async=0, 0876 step
    1) and with the code before 0876 (model_publish_async=0); verify checks every constant's dedup against the linear search
    (merge_diff 0). Variants: the deferred list recorded before the immediate context's Maps (its references resolved at
    the execution), and the deferred context's own WRITE_DISCARD maps."""
    images = {}
    first = 3 if "--defer-early" not in extra else 4
    for pub, merge, want in MERGE_ARMS:
        tag = "p%s_m%s" % (pub, merge or "d")
        r = shellrun.Run(tmp_path / tag, hidden_desktop, "mfmerge" + tag)
        try:
            m = Mf(r, mtable[0])
            m.run.set_ini(model_publish_async=pub)
            if merge is not None:
                m.run.set_ini(model_merge_async=merge)
            m.go("--frames", "10", "--word", "0:6", *extra)
            fr = m.mframes()
            check_drops(fr, 6, first)
            assert all(x["check"] == "ok" for x in fr if x["seq"]), fr
            k = kframes(m)
            assert len(k) == len(fr) and sum(1 for v in k.values() if v[1]) >= len(fr) - 1, (k, fr)
            # the frame's image with the draw decisions it records (the cells each context drew or dropped)
            images[tag] = {x["f"]: (k[x["f"]], x["imm"], x["def_"]) for x in fr}
            t = m.mtotals()
            assert t["merge_async"] == want and t["merge_diff"] == 0, t
            if want:
                assert t["merge_n"] >= t["place_n"] > 0, t   # each frame's immediate list and its deferred list, queued and merged
                assert float(t["merge_ms"]) > 0, t
            else:
                assert t["merge_n"] == 0 and float(t["merge_ms"]) == 0, t
            assert t["off"] == 0 and t["place_miss"] == 0 and t["lost"] == 0, t
            assert any("model_merge_async=verify - TEST ONLY" in ln for ln in m.lines()) == (want == 2)
            assert any("model_merge_async=0 - the model records" in ln for ln in m.lines()) == (pub == "1" and merge == "0")
            assert not [ln for ln in m.lines() if "model_filter: LOUD" in ln], [ln for ln in m.lines() if "LOUD" in ln]
        finally:
            r.stop()
    # A warm-up frame (before `first`) may take other draw decisions from run to run, whatever the keys (the warm-up's
    # timing, cause not investigated; 2026-11-29: frame 1 of --defer-early dropped three cells in two of the four runs, one
    # with each merge); such a frame records other draws and is not compared. Every frame from `first` on takes the same
    # decisions in every run, and every frame with the same decisions must have the same image.
    base = images["p0_md"]
    for tag, im in images.items():
        assert set(im) == set(base), (tag, sorted(im), sorted(base))
        same = [f for f in im if im[f][1:] == base[f][1:]]
        assert all(f in same for f in im if f >= first), (tag, {f: (im[f][1:], base[f][1:]) for f in im if f not in same})
        diff = {f: (im[f][0], base[f][0]) for f in same if im[f][0] != base[f][0]}
        assert not diff, (tag, diff)


def test_merge_self_test(mf):
    """Ticket 0876 step 2, model_merge_selftest=1 (TEST ONLY): synthetic frames with many lists and up to thousands of
    distinct constants (the hash table grows, a cleared frame rebuilds it) merged with the linear dedup and with the hash
    table are equal byte for byte."""
    mf.run.set_ini(model_merge_selftest="1")
    mf.go("--frames", "3", "--word", "0:6")
    st = [ln for ln in mf.lines() if "merge self-test" in ln]
    assert len(st) == 1 and "the frames are equal" in st[0] and "LOUD" not in st[0], st
    n = re.search(r"(\d+) lists in 8 frames, up to (\d+) constants a frame, table up to (\d+) slots", st[0])
    assert n and int(n.group(1)) > 300 and int(n.group(2)) > 3000 and int(n.group(3)) >= 2 * int(n.group(2)), st


def test_kill_switch_hook_models(mf):
    mf.run.set_ini(hook_models="0")
    mf.go("--frames", "6", "--word", "0:6")
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert all(x["fs2"] == fs2(cannot(R_NO_HOOKS), cannot(R_NO_HOOKS)) for x in fr[3:]), [hex(x["fs2"]) for x in fr]
    assert any(re.search(r"\bhooks: .*\bmodels=0\b", ln) for ln in mf.lines())
    t = mf.mtotals()
    assert t["buf_init"] == 0 and t["tex_init"] == 0, t


@pytest.mark.parametrize("where", ["draw", "map", "create", "present", "execute"])
def test_fault_in_a_model_detour(mf, where):
    """One access violation in a model path: LOUD once, both filters off (every draw passes), the composite goes on."""
    mf.go("--frames", "7", "--word", "0:7", env={"VPSHELL_MODEL_FILTER_FAULT": where})
    loud = [ln for ln in mf.lines() if "unit_filter: LOUD: EXCEPTION" in ln]
    assert len(loud) == 1, [ln for ln in mf.lines() if "LOUD" in ln]
    fr = mf.mframes()
    assert fr[-1]["imm"] == ALL_P and fr[-1]["def_"] == ALL_P, fr
    assert fr[-1]["fs2"] == fs2(cannot(R_EXCEPTION), cannot(R_EXCEPTION)), hex(fr[-1]["fs2"])
    assert mf.uframes()[-1]["imm"] == "P" * 12 and mf.uframes()[-1]["fstate"] == cannot(R_EXCEPTION)
    rows = shellrun.stats(mf.lines())
    assert rows and not any(r["disabled"] for r in rows)


def test_partial_test_table_refused(mf, mtable):
    mf.go("--frames", "4", "--word", "0:7", table=mtable[1])
    assert any("TEST TABLE" in ln and "REFUSED" in ln and "give all of 12..21" in ln for ln in mf.lines())
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P for x in fr) and fr[-1]["fs2"] == fs2(cannot(R_TABLE_REFUSED), cannot(R_TABLE_REFUSED)), fr


# ---------------------------------------------------------------------------------------------------------------------
# Path 2 for the model programs (the fake EXE image holds their create sites)
# ---------------------------------------------------------------------------------------------------------------------
def test_path2_resolves_the_model_programs(mf):
    mf.go("--frames", "6", "--fake-exe", "--word", "0:7")
    assert any("model_filter: path 2: 10 of 10 programs resolved" in ln for ln in mf.lines())
    assert any("unit_filter: path 2: 12 of 12 programs resolved" in ln for ln in mf.lines())
    check_drops(mf.mframes(), 6, 3)
    t = mf.mtotals()
    assert t["path2"] == "resolved" and all(v["resolved"] == 1 and v["created"] == 0 for v in t["progs"].values()), t


@pytest.mark.parametrize("bad", ["mblob", "mstore"])
def test_path2_model_refusal_keeps_the_units(mf, bad):
    mf.go("--frames", "6", "--fake-exe", "--fake-bad", bad, "--word", "0:7")
    ref = [ln for ln in mf.lines() if "model_filter: path 2 REFUSED" in ln]
    assert len(ref) == 1, ref
    assert any("unit_filter: path 2: 12 of 12 programs resolved" in ln for ln in mf.lines())
    fr = mf.mframes()
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr), fr
    assert fr[-1]["fs2"] == fs2(cannot(R_PATH2_REFUSED), cannot(R_PATH2_REFUSED)), hex(fr[-1]["fs2"])
    loud = [ln for ln in mf.lines() if "model_filter: LOUD" in ln]
    assert len(loud) == 2 and all("path 2 REFUSED" in ln for ln in loud), loud
    assert all(x["imm"] == UNITS_DROPPED for x in mf.uframes() if x["f"] >= 1)


def test_path2_shared_pattern_refuses_both(mf):
    mf.go("--frames", "5", "--fake-exe", "--fake-bad", "level", "--word", "0:7")
    assert any("model_filter: path 2 REFUSED" in ln for ln in mf.lines())
    assert any("unit_filter: path 2 REFUSED" in ln for ln in mf.lines())
    assert all(x["imm"] == ALL_P for x in mf.mframes())


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0719: the cached map (model_map_cache; unit_filter.cpp g_mapCache). A WRITE_DISCARD map of a DYNAMIC buffer that
# is not a constant buffer (here the instance stream, the skinned ids and the palette) gets a staging of ordinary memory;
# its Unmap forwards the pages written. The host's --map-check reads each buffer back from the driver after the frame's
# command list ran and compares it with what it wrote; the reader checks the records as everywhere above.
# ---------------------------------------------------------------------------------------------------------------------
MAP_MODES = {
    "whole": [],
    "split": ["--map-mode", "split", "--minst", "200"],   # WRITE_DISCARD of the first half, WRITE_NO_OVERWRITE of the rest
    "noover": ["--map-mode", "noover"],                   # initial data, only WRITE_NO_OVERWRITE: the direct path always
    "pad": ["--map-pad", "65536"],                        # 64 KB past the copy's mark, written every frame: forwarded too
    "def": ["--map-def"],                                 # the deferred context's own WRITE_DISCARD maps
}


def map_lines(mf):
    out = []
    for ln in mf.run.log_lines("host"):
        m = re.search(r"\] B (\d+) inst=(\S+) ids=(\S+) pal=(\S+)(?: cb1=(\S+))?$", ln)   # ticket 0925: cb1
        if m:
            out.append(dict(f=int(m.group(1)), inst=m.group(2), ids=m.group(3), pal=m.group(4), cb1=m.group(5)))
    return out


@pytest.mark.parametrize("cache", ["0", "1", "verify"])
@pytest.mark.parametrize("mode", list(MAP_MODES))
def test_map_cache_keeps_buffers_and_records(mf, cache, mode):
    """Every key value and map pattern: the driver's buffers hold exactly what the host wrote (every frame), the drops
    and records are those of the direct path, and the counters say which path each map took."""
    mf.run.set_ini(model_map_cache=cache)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["map_cache"] == {"0": 0, "1": 1, "verify": 2}[cache], t
    assert t["stage_fail"] == 0 and t["ww_fail"] == 0 and t["om_full"] == 0, t
    if cache == "0":
        assert t["map_cached"] == 0 and t["fwd_kb"] == 0 and t["stage_kb"] == 0 and t["map_direct"] > 0, t
        assert any("model_filter: model_map_cache=0" in ln for ln in mf.lines())
    else:
        assert t["map_cached"] > 0 and t["fwd_kb"] > 0 and t["stage_kb"] >= 64, t
    if cache == "verify":
        assert t["verify_kb"] > 0 and t["verify_bad"] == 0 and t["late_pages"] == 0, t
        assert t["rec_diff"] == 0 and "rec_kb" in t, t   # every record read equals the direct path's copy
        assert any("model_map_cache=verify - TEST ONLY" in ln for ln in mf.lines())
    if mode in ("split", "noover"):
        assert t["map_direct"] > 0, t   # the WRITE_NO_OVERWRITE maps
    if mode == "pad" and cache != "0":
        assert t["fwd_kb"] >= 4 * 64, t   # the pad's 64 KB in every cached frame (the copy's mark stays below it)


def test_map_cache_constant_buffers_stay_direct(mf):
    """cb0 (mapped per single draw on both contexts) and cb1 are constant buffers: never cached (the driver gives them
    cached memory already), so with the default key the direct maps outnumber the cached ones here."""
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    t = mf.mtotals()
    assert t["map_cache"] == 1 and t["map_cached"] > 0 and t["map_direct"] > t["map_cached"], t
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" for x in map_lines(mf))


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0925: no CPU read of driver memory in the model capture (model_capture_staging; unit_filter.cpp g_capStage, the
# proxy's VPSHELL_MODEL_CAPTURE_STAGING from VP64Options.ini [Performance] ModelCaptureStaging). (a) a constant buffer's
# WRITE_DISCARD map on write-combined memory gets a cached staging forwarded whole at Unmap; (b) a cached map's tail is
# forwarded from the staging instead of read. The stand-in's adapter gives cached constant buffers, so (a) is driven by
# the Wine stub (model_direct_wine=1: every buffer counts as write-combined, as under Wine/Proton). The bytes the host wrote
# must reach the driver (--map-check, cb1 included), the records must check, and with model_map_cache=verify every
# forward is read back (verify_bad) and every record read equals the driver's bytes after the forward (rec_diff).
# ---------------------------------------------------------------------------------------------------------------------
def staging_case(mf, mode, cache="verify", stage="1", wine="1"):
    kv = dict(model_map_cache=cache, model_capture_staging=stage)
    if wine is not None:
        kv["model_direct_wine"] = wine
    mf.run.set_ini(**kv)
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES[mode])
    check_drops(mf.mframes(), 6, 3)
    b = map_lines(mf)
    assert [x["f"] for x in b] == list(range(8)), b
    assert all(x["inst"] == "ok" and x["ids"] == "ok" and x["pal"] == "ok" and x["cb1"] == "ok" for x in b), b
    t = mf.mtotals()
    assert t["stage_fail"] == 0 and t["ww_fail"] == 0 and t["om_full"] == 0 and t["map_cb"] > 0, t
    if cache == "verify":
        assert t["verify_bad"] == 0 and t["rec_diff"] == 0 and t["late_pages"] == 0 and t["verify_kb"] > 0, t
    return t


def test_capture_staging_on_by_default(mf):
    """Ticket 0980 (D340): unset (empty, as a compositor without the proxy's variable and without the key in its ini) =
    on: the tail forwarded from the staging, nothing read back for it; this adapter's constant buffers are cached, so none
    is staged unless VirtualQuery flags one; one line names the key in force."""
    mf.run.set_ini(model_map_cache="1", model_capture_staging="")
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES["split"])
    check_drops(mf.mframes(), 6, 3)
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 1 and t["map_cb"] > 0 and t["stage_fail"] == 0, t
    assert t["tail_fwd_kb"] > 0 and t["tail_kb"] == 0 and t["map_noover"] > 0, t
    flagged = [x for x in mf.lines() if "model_filter: direct maps: the first write-combined/uncached one" in x]
    if not flagged:
        assert t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    ln = [x for x in mf.lines() if "model_filter: model_capture_staging=1" in x]
    assert len(ln) == 1 and "CONFIG ERROR" not in "".join(mf.lines()), ln


def test_capture_staging_off_when_set_0(mf):
    """Key 0 (a player's ModelCaptureStaging = 0): nothing staged, nothing forwarded from the staging, the tail read as
    before 0925; the counters still say how many constant-buffer and WRITE_NO_OVERWRITE maps the copy saw."""
    mf.run.set_ini(model_map_cache="1", model_capture_staging="0")
    mf.go("--frames", "8", "--word", "0:6", "--map-check", *MAP_MODES["split"])
    check_drops(mf.mframes(), 6, 3)
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 0 and t["map_cb"] > 0 and t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    assert t["tail_fwd_kb"] == 0 and t["tail_kb"] > 0 and t["map_noover"] > 0, t
    assert not any("model_capture_staging" in ln for ln in mf.lines())


@pytest.mark.parametrize("cache", ["1", "verify"])
@pytest.mark.parametrize("mode", list(MAP_MODES))
def test_capture_staging_under_wine_keeps_buffers_and_records(mf, cache, mode):
    """Key on, every buffer write-combined (the Wine stub): every constant-buffer WRITE_DISCARD map is staged and forwarded
    whole (cb0 per draw on both contexts, cb1 per frame), the tail is forwarded instead of read, nothing else changes."""
    t = staging_case(mf, mode, cache)
    assert t["capture_staging"] == 1 and t["map_cb_staged"] == t["map_cb"], t
    assert t["cb_fwd_kb"] * 1024 >= t["map_cb"] * 256 - 1024, t   # whole buffers: 256 B (cb0) or 352 B (cb1) a map
    assert t["tail_kb"] == 0, t   # nothing read back from the driver's memory for a tail
    if mode == "split":
        assert t["tail_fwd_kb"] > 0, t   # the WRITE_DISCARD half's unwritten pages below the draws' mark
    if mode in ("split", "noover"):
        assert t["map_noover"] > 0 and t["map_direct"] > 0, t   # WRITE_NO_OVERWRITE stays direct
    assert t["map_direct"] == t["map_noover"], t   # every other map of interest is cached or staged
    ln = [x for x in mf.lines() if "model_filter: model_capture_staging=1" in x]
    assert len(ln) == 1 and "(under Wine/Proton: every one)" in ln[0], ln


@pytest.mark.parametrize("mode", ["whole", "split"])
def test_capture_staging_on_windows_cached_constant_buffers_stay_direct(mf, mode):
    """Key on, the Wine probe stubbed to Windows: constant buffers that VirtualQuery does not flag (this adapter's) stay on
    the direct path; the tail is still forwarded from the staging (part b does not depend on the memory kind)."""
    t = staging_case(mf, mode, "verify", "1", "0")
    flagged = [x for x in mf.lines() if "model_filter: direct maps: the first write-combined/uncached one" in x]
    if not flagged:
        assert t["map_cb_staged"] == 0 and t["cb_fwd_kb"] == 0, t
    assert t["tail_kb"] == 0 and (mode != "split" or t["tail_fwd_kb"] > 0), t


def test_capture_staging_off_matches_on_records(mf):
    """Key 0 under the Wine stub: 0943's route (streaming reads of every direct map), nothing staged."""
    t = staging_case(mf, "split", "verify", "0")
    assert t["capture_staging"] == 0 and t["map_cb_staged"] == 0 and t["tail_fwd_kb"] == 0 and t["tail_kb"] > 0, t


def test_capture_staging_needs_map_cache(mf):
    """Key on with model_map_cache=0: every map direct, one line says the key has no effect."""
    mf.run.set_ini(model_map_cache="0", model_capture_staging="1", model_direct_wine="1")
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 0 and t["map_cb_staged"] == 0 and t["map_cached"] == 0 and t["cb_fwd_kb"] == 0, t
    assert any("model_capture_staging=1 has no effect: model_map_cache=0" in ln for ln in mf.lines())


def test_capture_staging_bad_value(mf):
    """A value that is not 0 or 1: a CONFIG ERROR line and the default, 1 since ticket 0980 (D340): under the Wine stub
    every constant-buffer map staged."""
    mf.run.set_ini(model_capture_staging="yes", model_direct_wine="1")
    mf.go("--frames", "6", "--word", "0:6", "--map-check")
    assert all(x["cb1"] == "ok" for x in map_lines(mf))
    t = mf.mtotals()
    assert t["capture_staging"] == 1 and t["map_cb"] > 0 and t["map_cb_staged"] == t["map_cb"], t
    assert any("CONFIG ERROR model_capture_staging='yes' (0 or 1): 1" in ln for ln in mf.lines())


# ---------------------------------------------------------------------------------------------------------------------
# Ticket 0788: the one-frame hold of a newly droppable key (research/05-graphics-composition/lategame-model-flash.md).
# The server draws frame P from the tap of Present P-1; a draw passed in frame P-1 and dropped in frame P was drawn by
# nobody in P. So the first frame a key is droppable its draws pass once more and are recorded HELD (the server draws
# that record in the next frame); they are dropped from the frame after on.
# ---------------------------------------------------------------------------------------------------------------------
LATCHED6 = [i for i, b in enumerate(CELL_BITS) if b & (CITIES | LANDMARKS)]


def hframes(mf):
    """Per frame: the HELD records of the frame's tap (the host's "H" line)."""
    out = {}
    for ln in mf.run.log_lines("host"):
        m = re.search(r"\] H (\d+) nheld=(\d+)", ln)
        if m:
            out[int(m.group(1))] = int(m.group(2))
    return out


def first_d(fr):
    """Per (context, cell): the first frame the cell was dropped in, or None."""
    return {(ctx, i): next((x["f"] for x in fr if x[ctx][i] == "D"), None) for ctx in ("imm", "def_") for i in range(9)}


def test_hold_delays_each_newly_droppable_key_one_frame(mf):
    """Hold on (the product's default): each key's draws are recorded HELD exactly once (both contexts, in the frame
    before their first drop), no cell is dropped in the frame its key is held, every DROPPED record still matches a
    dropped cell (the reader's check)."""
    mf.go("--frames", "9", "--word", "0:6", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    check_drops(fr, 6, 4)
    fd = first_d(fr)
    assert all(fd[(c, i)] is not None for c in ("imm", "def_") for i in LATCHED6), fd
    assert all(fd[(c, i)] is None for c in ("imm", "def_") for i in range(9) if i not in LATCHED6), fd
    assert sum(h.values()) == 2 * len(LATCHED6), h
    for c in ("imm", "def_"):
        for i in LATCHED6:
            assert h.get(fd[(c, i)] - 1, 0) > 0, (c, i, fd, h)
    t = mf.mtotals()
    assert t["held"] == 2 * len(LATCHED6) and t["mismatch"] == 0 and t["place_miss"] == 0, t
    assert not [ln for ln in mf.lines() if "model_filter: LOUD" in ln], [ln for ln in mf.lines() if "LOUD" in ln]


def test_hold_against_the_old_rule(tmp_path, hidden_desktop, built, mtable):
    """The same run with C5_SHELL_MODEL_HOLD=0 (the diagnostic switch): each cell's first drop is exactly one frame earlier, no record is HELD,
    the counter stays 0 and the log names the test key."""
    first = {}
    for hold in (True, False):
        r = shellrun.Run(tmp_path / ("h%d" % hold), hidden_desktop, "mfhold%d" % hold)
        try:
            m = Mf(r, mtable[0])
            m.go("--frames", "9", "--word", "0:6", hold=hold)
            first[hold] = first_d(m.mframes())
            if not hold:
                assert sum(hframes(m).values()) == 0 and m.mtotals()["held"] == 0
                assert any("C5_SHELL_MODEL_HOLD=0 - DIAGNOSTIC" in ln for ln in m.lines())
            else:
                assert not any("C5_SHELL_MODEL_HOLD" in ln for ln in m.lines())
        finally:
            r.stop()
    for k, v in first[False].items():
        assert (first[True][k] is None) == (v is None), (k, first)
        if v is not None:
            assert first[True][k] == v + 1, (k, first)


def test_hold_again_after_the_bits_were_cleared(mf):
    """Cleared at frame 5 and latched again at frame 9: the keys were not droppable in the frames between, so each is held
    once more before its drops start again (two holds per key in the run)."""
    mf.go("--frames", "15", "--word", "0:6", "--word", "5:0", "--word", "9:6", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    assert sum(h.values()) == 4 * len(LATCHED6), h
    assert all(x["imm"] == ALL_P and x["def_"] == ALL_P for x in fr if 6 <= x["f"] <= 10), fr
    assert any(x["imm"] == expect(6) for x in fr if x["f"] >= 11), fr
    # frames whose tap is new (while the bits are clear nothing is tapped and the host reads the last tap again)
    new = [x for i, x in enumerate(fr) if x["seq"] and (i == 0 or x["seq"] != fr[i - 1]["seq"])]
    assert len(new) >= 10 and all(x["check"] == "ok" for x in new), [(x["f"], x["seq"], x["check"]) for x in new if x["check"] != "ok"]


def test_hold_when_the_identity_set_arrives(mf):
    """The set published at frame 4 (no drops before): the first frame the keys are in the set they are held, so the drops
    start one frame later than in test_identity_set_late."""
    mf.go("--frames", "10", "--word", "0:6", "--set-at", "4", hold=True)
    fr, h = mf.mframes(), hframes(mf)
    assert all(x["imm"] == ALL_P for x in fr if x["f"] <= 5), fr
    assert all(x["imm"] == expect(6) and x["check"] == "ok" for x in fr if x["f"] >= 7), fr
    assert sum(h.values()) == 2 * len(LATCHED6), h
