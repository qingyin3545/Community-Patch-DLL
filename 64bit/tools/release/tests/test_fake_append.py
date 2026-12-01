"""Ticket 0954: the fake tools' call log keeps every line when several processes append at once.

test_validated_tier_major's test_two_local_jobs_and_a_testbed runs two local longgames jobs at the same time; each
fake logs its call to one $FAKE_CALLS file. With open(path, 'a') on Windows a line was lost now and then ("1 != 2",
2026-11-29), because the C runtime's append is a seek to the end and a write, not one step. fake_append.append_line
is the fix; these tests hold it to that.

    python -I -X utf8 -m pytest -q tools/release/tests/test_fake_append.py
"""
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from fake_append import append_line  # noqa: E402

FAKE = HERE / 'fake_validated_tool.py'
WORKER = '''import sys, time
sys.path.insert(0, sys.argv[1])
from fake_append import append_line
path, who, n, start = sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5])
while time.time() < start:
    pass
for i in range(n):
    append_line(path, '%03d %06d ' % (who, i) + 'x' * 60)
'''


class AppendLine(unittest.TestCase):
    def setUp(self):
        self._td = tempfile.TemporaryDirectory()
        self.tmp = Path(self._td.name)

    def tearDown(self):
        self._td.cleanup()

    def test_creates_and_appends(self):
        p = self.tmp / 'calls.txt'
        append_line(p, 'one')
        append_line(p, 'two ü')
        self.assertEqual(p.read_text(encoding='utf-8').splitlines(), ['one', 'two ü'])

    def test_missing_folder_raises_and_writes_nothing(self):
        p = self.tmp / 'no-such-folder' / 'calls.txt'
        with self.assertRaises(OSError):
            append_line(p, 'lost')
        self.assertFalse(p.parent.exists())

    def test_concurrent_processes_lose_no_line(self):
        # 8 processes x 200 lines, all starting at one moment. Before the fix the same load lost 14.4 % of the lines
        # (server/evidence/0954/append_race.py, 2026-11-29: 2300 of 16000).
        p, procs, n = self.tmp / 'calls.txt', 8, 200
        start = time.time() + 1.5
        ps = [subprocess.Popen([sys.executable, '-I', '-c', WORKER, str(HERE), str(p), str(w), str(n), repr(start)])
              for w in range(procs)]
        self.assertEqual([x.wait(timeout=120) for x in ps], [0] * procs)
        lines = p.read_text(encoding='utf-8').splitlines()
        self.assertEqual(len(lines), procs * n)
        self.assertEqual(len(set(lines)), procs * n)
        self.assertTrue(all(len(ln) == 71 and ln.endswith('x' * 60) for ln in lines))

    def test_fake_tool_logs_every_concurrent_call(self):
        # the fake itself, as the wholegames stage runs it: several at once, each one line in $FAKE_CALLS
        import os
        calls = self.tmp / 'calls.txt'
        env = dict(os.environ, FAKE_CALLS=str(calls), FAKE_DIR=str(self.tmp))
        ps = [subprocess.Popen([sys.executable, '-I', str(FAKE), 'visualcheck', f'call-{i}'], env=env)
              for i in range(12)]
        self.assertEqual([x.wait(timeout=120) for x in ps], [0] * 12)
        got = sorted(calls.read_text(encoding='utf-8').splitlines())
        self.assertEqual(got, sorted(f'visualcheck call-{i}' for i in range(12)))


if __name__ == '__main__':
    unittest.main()
