"""Hermetic tests of tools/release/iapatch.py (ticket 0825): the per-pin instruments patch, its pick and its
git apply --check, on a fake fork made here. Nothing is written outside a temporary folder.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -X utf8 -m pytest -q tools/release/tests/test_iapatch.py
"""
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
import iapatch  # noqa: E402
sys.path.insert(0, str(HERE))
import export_fixture as xf  # noqa: E402

SRC = 'CvGameCoreDLL_Expansion2'
LINES = [f'line {i}' for i in range(1, 41)]


def git(repo, *a):
    r = subprocess.run(['git', '-C', str(repo)] + [str(x) for x in a], capture_output=True, text=True, check=True)
    return r.stdout.strip()


def write(p: Path, lines, crlf=False):
    p.parent.mkdir(parents=True, exist_ok=True)
    nl = '\r\n' if crlf else '\n'
    p.write_bytes((nl.join(lines) + nl).encode())


class Fixture(unittest.TestCase):
    """A fork: tag T (a.cpp, 'two words.h', Lua/b.h), pin P1 (b.h changed near its end), pin P2 = P1 + a.cpp's top
    changed, and S, a commit of its own whose tree equals P1's. ia-<P1>.patch changes a.cpp's top and bottom and
    b.h's top; it applies to T and P1, not to P2 (a.cpp's top hunk)."""

    def setUp(self):
        self._td = tempfile.TemporaryDirectory()
        self.tmp = Path(self._td.name)
        f = self.fork = self.tmp / 'fork'
        f.mkdir()
        git(f, 'init', '-q')
        git(f, 'config', 'user.email', 't@example.invalid')
        git(f, 'config', 'user.name', 'test')
        git(f, 'config', 'core.autocrlf', 'false')
        write(f / SRC / 'a.cpp', LINES)
        write(f / SRC / 'two words.h', LINES)
        write(f / SRC / 'Lua' / 'b.h', LINES, crlf=True)
        git(f, 'add', '-A')
        git(f, 'commit', '-q', '-m', 'tag')
        self.tag = git(f, 'rev-parse', 'HEAD')
        write(f / SRC / 'Lua' / 'b.h', LINES[:35] + ['pin change'] + LINES[35:], crlf=True)
        git(f, 'commit', '-q', '-am', 'pin 1')
        self.p1 = git(f, 'rev-parse', 'HEAD')
        # the patch, made on P1: a.cpp top and bottom, b.h top, 'two words.h' (a path with a space)
        write(f / SRC / 'a.cpp', ['instrument top'] + LINES + ['instrument bottom'])
        write(f / SRC / 'Lua' / 'b.h', ['instrument'] + LINES[:35] + ['pin change'] + LINES[35:], crlf=True)
        write(f / SRC / 'two words.h', LINES[:20] + ['instrument'] + LINES[20:])
        self.patch_bytes = subprocess.run(['git', '-C', str(f), 'diff'], capture_output=True, check=True).stdout
        git(f, 'checkout', '-q', '--', '.')
        write(f / SRC / 'a.cpp', ['pin 2 top'] + LINES[1:])
        git(f, 'commit', '-q', '-am', 'pin 2')
        self.p2 = git(f, 'rev-parse', 'HEAD')
        # S: P1's tree under another commit (a release branch that equals a pin)
        self.same = git(f, 'commit-tree', f'{self.p1}^{{tree}}', '-p', self.tag, '-m', 'same tree as pin 1')
        self.ia = self.tmp / 'ia'
        self.ia.mkdir()
        self.p1_patch = self.ia / f'ia-{self.p1[:9]}.patch'
        self.p1_patch.write_bytes(self.patch_bytes)
        self.gitf = iapatch.git_in(f)

    def tearDown(self):
        self._td.cleanup()


class TestPick(Fixture):
    def test_pin_patches_reads_only_pin_names(self):
        (self.ia / 'notes.txt').write_text('x')
        (self.ia / 'ia-xyz.patch').write_text('x')
        (self.ia / 'ia-b0bce8c2f-0766.patch').write_text('x')   # a by-base row's name, not a pin's
        self.assertEqual(iapatch.pin_patches(self.ia), [(self.p1[:9], self.p1_patch)])
        self.assertEqual(iapatch.pin_patches(self.tmp / 'none'), [])
        self.assertEqual(iapatch.pin_of(self.p1_patch), self.p1[:9])
        self.assertIsNone(iapatch.pin_of(Path('ia-b0bce8c2f-0766.patch')))

    def test_the_pin_itself_takes_its_patch(self):
        p, how = iapatch.by_pin(self.p1, self.gitf, self.ia)
        self.assertEqual((p, how), (self.p1_patch, f'pin {self.p1[:9]}: {self.p1_patch.name}'))

    def test_a_commit_with_the_pins_tree_takes_its_patch(self):
        p, how = iapatch.by_pin(self.same, self.gitf, self.ia)
        self.assertEqual(p, self.p1_patch)
        self.assertTrue(how.startswith(f'same tree as pin {self.p1[:9]}'), how)
        # without git only the name counts
        self.assertIsNone(iapatch.by_pin(self.same, None, self.ia)[0])

    def test_another_commit_has_no_pin_patch(self):
        p, why = iapatch.by_pin(self.p2, self.gitf, self.ia)
        self.assertIsNone(p)
        self.assertIn(f'no ia-<pin>.patch in {self.ia} for {self.p2[:9]}', why)

    def test_two_files_for_one_pin_refuse(self):
        (self.ia / f'ia-{self.p1[:12]}.patch').write_bytes(self.patch_bytes)
        with self.assertRaises(iapatch.IaPatchError) as c:
            iapatch.by_pin(self.p1, self.gitf, self.ia)
        self.assertIn('2 instruments patches name the commit', str(c.exception))

    def rows(self):
        row = self.tmp / 'ia-row-1.patch'
        row.write_bytes(self.patch_bytes)
        return [{'name': 'row', 'base': self.tag, 'base_name': 'Release-T', 'patch': str(row)}], row

    def test_the_pin_patch_wins_over_the_base_row(self):
        rows, _row = self.rows()
        p, how = iapatch.pick(self.p1, self.gitf, rows, self.ia)
        self.assertEqual(p, self.p1_patch)

    def test_no_pin_patch_falls_back_to_the_base_row(self):
        rows, row = self.rows()
        p, how = iapatch.pick(self.p2, self.gitf, rows, self.ia)
        self.assertEqual((p, how), (row, f'by base: Release-T ({self.tag[:9]}), row\'s patch'))

    def test_neither_names_both_reasons(self):
        rows = [{'name': 'x', 'base': '0123456789' * 4, 'base_name': 'unknown', 'patch': str(self.p1_patch)}]
        p, why = iapatch.pick(self.p2, self.gitf, rows, self.ia)
        self.assertIsNone(p)
        self.assertTrue(why.startswith(f'the i0 commit {self.p2[:9]} contains none'), why)
        self.assertIn('no ia-<pin>.patch', why)


class TestParse(unittest.TestCase):
    def test_paths_and_hunks(self):
        d = (b'diff --git a/x/a.cpp b/x/a.cpp\r\nindex 1..2 100644\r\n--- a/x/a.cpp\r\n+++ b/x/a.cpp\r\n'
             b'@@ -1,3 +1,4 @@ int f()\r\n+a\r\n ctx\r\n@@ -10,3 +11,4 @@ int g()\r\n+b\r\n'
             b'diff --git a/x/two words.h b/x/two words.h\n--- a/x/two words.h\t\n+++ b/x/two words.h\t\n@@ -5 +5 @@\n-q\n+r\n'
             b'diff --git "a/x/\\303\\244.h" "b/x/\\303\\244.h"\n--- "a/x/\\303\\244.h"\n+++ "b/x/\\303\\244.h"\n'
             b'@@ -1 +1 @@\n-q\n+r\n'
             b'diff --git a/x/new.h b/x/new.h\nnew file mode 100644\n--- /dev/null\n+++ b/x/new.h\n@@ -0,0 +1 @@\n+n\n'
             b'diff --git a/x/old.h b/x/moved.h\nsimilarity index 90%\nrename from x/old.h\nrename to x/moved.h\n')
        info = iapatch.parse(d)
        self.assertEqual(info['old'], ['x/a.cpp', 'x/two words.h', 'x/ä.h', 'x/old.h'])
        self.assertEqual(info['hunks']['x/a.cpp'], ['@@ -1,3 +1,4 @@ int f()', '@@ -10,3 +11,4 @@ int g()'])
        self.assertEqual(info['hunks']['x/two words.h'], ['@@ -5 +5 @@'])
        self.assertEqual(info['hunks']['x/new.h'], ['@@ -0,0 +1 @@'])


class TestCheck(Fixture):
    def test_applies_on_its_pin_and_on_the_tag(self):
        for c in (self.p1, self.tag, self.same):
            res = iapatch.check(self.fork, c, self.p1_patch, self.tmp / 'scratch')
            self.assertTrue(res.ok, (c, res.errors))
            self.assertEqual(res.files, 3)
            self.assertTrue(res.line().startswith(f'OK {self.p1_patch.name} on {c[:9]} (3 files'), res.line())
        self.assertEqual(list((self.tmp / 'scratch').iterdir()), [], 'the throw-away trees are removed')

    def test_a_rejected_hunk_is_named(self):
        res = iapatch.check(self.fork, self.p2, self.p1_patch)
        self.assertFalse(res.ok)
        self.assertEqual(len(res.rejected), 1, res.rejected)
        self.assertRegex(res.rejected[0], r'^CvGameCoreDLL_Expansion2/a\.cpp hunk #1 @@ -1,\d+ \+1,\d+ @@')
        self.assertTrue(res.line().startswith(f'FAIL {self.p1_patch.name} on {self.p2[:9]}: does not apply: '
                                              'CvGameCoreDLL_Expansion2/a.cpp hunk #1'), res.line())
        s = res.summary()
        self.assertTrue(s.startswith(f'the instruments patch {self.p1_patch.name} does not apply to {self.p2[:9]} '
                                     '(1 hunk rejected: CvGameCoreDLL_Expansion2/a.cpp hunk #1'), s)

    def test_a_file_missing_at_the_commit_fails_with_gits_error(self):
        bad = self.tmp / 'bad.patch'
        bad.write_text('diff --git a/nothere.cpp b/nothere.cpp\n--- a/nothere.cpp\n+++ b/nothere.cpp\n'
                       '@@ -1 +1 @@\n-x\n+y\n')
        res = iapatch.check(self.fork, self.p1, bad)
        self.assertFalse(res.ok)
        self.assertTrue(any('nothere.cpp' in e for e in res.errors), res.errors)
        self.assertIn('nothere.cpp', res.summary())

    def test_an_unknown_commit_is_an_error(self):
        with self.assertRaises(iapatch.IaPatchError):
            iapatch.check(self.fork, 'f' * 40, self.p1_patch)

    def test_the_check_writes_nothing_in_the_fork(self):
        before = git(self.fork, 'status', '--porcelain')
        iapatch.check(self.fork, self.p2, self.p1_patch)
        self.assertEqual(git(self.fork, 'status', '--porcelain'), before)


class TestMain(Fixture):
    def run_main(self, *args):
        lines = []
        rc = iapatch.main([str(a) for a in args], out=lines.append)
        return rc, lines

    def deps(self, commit):
        d = self.tmp / f'deps-{commit[:7]}'
        d.mkdir()
        (d / 'i0.lock').write_text(f'repository = x\nbranch = i0\ncommit = {commit}\n')
        return d

    def test_default_checks_the_lock_and_every_pin_file(self):
        rc, lines = self.run_main('--fork', self.fork, '--ia-dir', self.ia, '--deps', self.deps(self.p1))
        self.assertEqual(rc, 0, lines)
        self.assertEqual(len([ln for ln in lines if ln.startswith('OK ')]), 2, lines)
        self.assertIn('[deps/i0.lock; pin', lines[0])
        self.assertEqual(lines[-1], 'iapatch: 2 of 2 apply')

    def test_a_lock_commit_whose_patch_does_not_apply_is_exit_1(self):
        # P2 has no pin file: the by-base rows of stages/build.py name bases the fake fork lacks
        rc, lines = self.run_main('--fork', self.fork, '--ia-dir', self.ia, '--deps', self.deps(self.p2))
        self.assertEqual(rc, 1, lines)
        self.assertTrue(lines[0].startswith(f'FAIL deps/i0.lock {self.p2[:9]}: no instruments patch'), lines[0])

    def test_commit_with_patch_names_the_rejected_hunk(self):
        rc, lines = self.run_main('--fork', self.fork, '--commit', self.p2[:9], '--patch', self.p1_patch)
        self.assertEqual(rc, 1, lines)
        self.assertIn('a.cpp hunk #1', lines[0])
        rc, lines = self.run_main('--fork', self.fork, '--commit', self.p1, '--patch', self.p1_patch)
        self.assertEqual(rc, 0, lines)

    def test_usage_errors_are_exit_2(self):
        self.assertEqual(self.run_main('--fork', self.tmp / 'nofork')[0], 2)
        self.assertEqual(self.run_main('--fork', self.fork, '--commit', 'xyz')[0], 2)
        self.assertEqual(self.run_main('--fork', self.fork, '--patch', self.tmp / 'none.patch')[0], 2)
        rc, lines = self.run_main('--fork', self.fork, '--commit', 'f' * 40, '--patch', self.p1_patch)
        self.assertEqual(rc, 1, lines)
        self.assertIn('has no such commit', lines[0])


class TestShippedPinPatches(unittest.TestCase):
    """The patches in tools/release/ia/ (not exported: skipped in an export)."""

    def setUp(self):
        xf.skip_without(iapatch.IA_DIR, "the per-pin instruments patches")
        xf.skip_without(REPO / 'deps' / 'i0.lock', "the 32-bit DLL's pin")

    def test_the_current_i0_pin_has_its_patch(self):
        lock = (REPO / 'deps' / 'i0.lock').read_text(encoding='utf-8')
        pin = re.search(r'(?m)^commit\s*=\s*([0-9a-f]{40})\s*$', lock).group(1)
        p, how = iapatch.by_pin(pin, None)
        self.assertIsNotNone(p, f'tools/release/ia/ has no ia-<pin>.patch for deps/i0.lock\'s pin {pin[:9]}')
        text = p.read_text(encoding='utf-8', errors='replace')
        self.assertIn('lua_pushcfunction(L, LuaExecCompile)', text)   # 4968's runner, no _G.loadstring
        added = [ln for ln in text.splitlines() if ln.startswith('+') and 'loadstring(' in ln and 'G.loadstring' in ln]
        self.assertEqual(added, [], 'the runner must not call _G.loadstring')

    def test_pin_patches_are_kept_byte_for_byte(self):
        attrs = (iapatch.IA_DIR / '.gitattributes').read_text(encoding='utf-8')
        self.assertRegex(attrs, r'(?m)^\*\.patch\s+-text\s*$')
        for _pin, p in iapatch.pin_patches():
            self.assertNotIn(b'\r\n', p.read_bytes()[:4096], f'{p.name}: CRLF (checked out with conversion?)')

    def test_every_pin_patch_is_listed_in_the_readme(self):
        readme = (iapatch.IA_DIR / 'README.md').read_text(encoding='utf-8')
        for _pin, p in iapatch.pin_patches():
            self.assertIn(f'`{p.name}`', readme)


if __name__ == '__main__':
    unittest.main()
