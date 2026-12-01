"""Hermetic tests of ticket 0894: the release instance stage on VP 5.5.

(1) proxy/tools/live/arm.py: a refused idle window (idle_window.py exit 4, a frame-capped instance) or a failed one is a
    step fault (exit 5, named in arm.json "faults"), not silence; --idle 0 runs no window; --timing launches with
    C5_TIMING=1; --checklist-skip reaches checklist.py as --skip.
(2) tools/release/stages/instance.py: arm_options() gives every arm --idle 0 and the VP 5.5 Tiny arm
    --checklist-skip leader_screen (its save has no met AI major at peace); 5.4.x takes and the huge arm skip nothing.

Every subprocess of arm.py is replaced by a fake; no game, instance, lock or tool runs.

Ticket 0949: arm.py is not exported (proxy/tools/ is private by omission), so in an export (a tree without tracker/)
the Arm cases skip, naming it; inside this repository a missing arm.py still fails (COMMON rule 9). The stage module is
imported as stages.instance, the name every other test and stage uses; tools/release/stages/ is not put on sys.path,
where its instance.py, pack.py, report.py and the rest would shadow same-named modules for the rest of a pytest run.

    python -I -X utf8 -m unittest discover -s tools/release/tests -p "test_instance_arm_0894.py" -v
"""
import importlib.util
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace as NS
from unittest import mock

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))
import export_fixture as xf  # noqa: E402

ARM = REPO / 'proxy' / 'tools' / 'live' / 'arm.py'


def load_arm():
    xf.skip_without(ARM, 'the live test-farm arm runner')
    spec = importlib.util.spec_from_file_location('arm_0894', ARM)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


class FakeWatch:
    def wait(self, timeout=None):
        return 0

    def kill(self):
        pass


class Arm(unittest.TestCase):
    def setUp(self):
        self.arm = load_arm()
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.calls = []        # (script name, args, env)
        self.idle_rc, self.idle_err, self.checklist_rc = 0, '', 0

    def fake_run(self, args, log, timeout=None, check=False, env=None):
        args = [str(a) for a in args]
        name = next((Path(a).name for a in args[1:] if a.endswith('.py')), args[2] if len(args) > 2 else '')
        if args[1:3] == ['-m', 'tools.harness.checklist']:
            name = 'checklist'
        self.calls.append((name, args, env))
        out, err, rc = '', '', 0
        if name == 'launch.py':
            out = json.dumps({'pid': 4242, 'startup_watch_ok': True, 'startup_watch': {'ok': True},
                              'guard_log': 'g.log'}) + '\n'
        elif name == 'idle_window.py':
            rc, err = self.idle_rc, self.idle_err
        elif name == 'checklist':
            rc = self.checklist_rc
        return NS(returncode=rc, stdout=out, stderr=err)

    def go(self, *extra):
        argv = ['arm.py', 'c5h-t', 'rel-tiny', '--ev', str(self.tmp / 'ev'), '--load', 'REL-x-TINY',
                '--turns', '10'] + list(extra)
        with mock.patch.object(self.arm, 'run', self.fake_run), \
                mock.patch.object(self.arm, 'mods_dir', lambda inst: self.tmp / 'cp'), \
                mock.patch.object(self.arm, 'newest_run', lambda cp: None), \
                mock.patch.object(self.arm.subprocess, 'Popen', lambda *a, **k: FakeWatch()), \
                mock.patch.object(self.arm.time, 'sleep', lambda s: None), \
                mock.patch.object(sys, 'argv', argv), \
                mock.patch('sys.stdout'):
            rc = self.arm.main()
        res = json.loads((self.tmp / 'ev' / 'rel-tiny' / 'arm.json').read_text(encoding='utf-8'))
        return rc, res

    def names(self):
        return [c[0] for c in self.calls]

    def test_a_refused_idle_window_is_a_step_fault(self):
        self.idle_rc = 4
        self.idle_err = ('idle_window: refused: instance c5h-t runs frame-capped (30 fps, declared by default): '
                         'relaunch it with `cli.py launch --timing` (or C5_TIMING=1)\n')
        rc, res = self.go()
        self.assertEqual(rc, 5)
        self.assertEqual(res['rc'], 5)
        self.assertEqual(res['idle_rc'], 4)
        self.assertEqual(len(res['faults']), 1, res['faults'])
        self.assertIn('idle_window exit 4: refused (frame-capped', res['faults'][0])
        self.assertIn('runs frame-capped', res['faults'][0])
        self.assertIn('checklist', self.names())     # the rest of the arm still runs
        self.assertIn('stop', ' '.join(self.calls[-2][1]))

    def test_a_failed_idle_window_is_a_step_fault(self):
        self.idle_rc = 1
        rc, res = self.go()
        self.assertEqual(rc, 5)
        self.assertEqual(res['faults'], ['idle_window exit 1: failed'])

    def test_idle_0_runs_no_window_and_passes(self):
        rc, res = self.go('--idle', '0')
        self.assertEqual(rc, 0, res)
        self.assertNotIn('idle_window.py', self.names())
        self.assertEqual(res['idle'], 'not run (--idle 0)')
        self.assertNotIn('idle_rc', res)
        self.assertEqual(res['faults'], [])

    def test_a_measured_window_passes(self):
        rc, res = self.go()
        self.assertEqual((rc, res['idle_rc'], res['faults']), (0, 0, []))

    def test_timing_launches_with_c5_timing(self):
        self.go('--idle', '0')
        env = next(c[2] for c in self.calls if c[0] == 'launch.py')
        self.assertIsNone(env)                          # capped by default: the caller's environment
        self.calls.clear()
        rc, res = self.go('--timing')
        env = next(c[2] for c in self.calls if c[0] == 'launch.py')
        self.assertEqual(env.get('C5_TIMING'), '1')
        self.assertTrue(res['timing'])
        self.assertEqual(rc, 0)

    def test_checklist_skip_reaches_the_checklist(self):
        rc, res = self.go('--idle', '0', '--checklist-skip', 'leader_screen')
        args = next(c[1] for c in self.calls if c[0] == 'checklist')
        self.assertEqual(args[args.index('--skip') + 1], 'leader_screen')
        self.assertEqual(res['checklist_skip'], ['leader_screen'])
        self.assertEqual(rc, 0)
        self.calls.clear()
        self.go('--idle', '0')
        args = next(c[1] for c in self.calls if c[0] == 'checklist')
        self.assertNotIn('--skip', args)

    def test_an_incomplete_checklist_is_still_a_fault(self):
        self.checklist_rc = 2       # 0868: leader_screen skipped without being asked
        rc, res = self.go('--idle', '0')
        self.assertEqual(rc, 5)
        self.assertEqual(res['faults'], ['checklist exit 2'])

    def test_negative_idle_is_a_usage_error(self):
        with self.assertRaises(SystemExit):
            self.go('--idle', '-1')


class StageOptions(unittest.TestCase):
    def setUp(self):
        from stages import instance as I
        self.I = I

    def test_5_5_tiny_arm_skips_leader_screen(self):
        ctx = NS(tag='Release-5.5')
        self.assertEqual(self.I.tiny_checklist_skip(ctx), ('leader_screen',))
        self.assertEqual(self.I.arm_options(ctx, 'tiny'), ['--idle', 0, '--checklist-skip', 'leader_screen'])
        self.assertEqual(self.I.arm_options(ctx, 'huge'), ['--idle', 0])   # the huge save keeps the step
        self.assertEqual(self.I.arm_options(NS(tag='Release-5.5-beta5'), 'tiny')[-1], 'leader_screen')

    def test_5_4_takes_skip_nothing(self):
        for tag in ('Release-5.4.8', 'Release-9.9.9', None):
            self.assertEqual(self.I.tiny_checklist_skip(NS(tag=tag)), (), tag)
            self.assertEqual(self.I.arm_options(NS(tag=tag), 'tiny'), ['--idle', 0], tag)

    def test_no_idle_window_in_the_stage(self):
        self.assertEqual(self.I.ARM_IDLE, 0)


if __name__ == '__main__':
    unittest.main()
