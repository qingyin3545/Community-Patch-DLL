"""Hermetic tests of tools/release/publish_check.py (ticket 0992): the read-only check that a release's export tag, PGO
profile and checksums are on the fork before it goes public. A fake fork (a local git repository), a clone of it, a
build record and a release folder are made here; "online" means the fork is reached by its local path, so no test
touches the network or gh. Nothing is written outside a temporary folder.

    PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -X utf8 -m pytest -q tools/release/tests/test_publish_check.py
"""
import hashlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import publish_check as pc  # noqa: E402

GIT_ENV = dict(os.environ, GIT_AUTHOR_NAME='t', GIT_AUTHOR_EMAIL='t@example.invalid', GIT_COMMITTER_NAME='t',
               GIT_COMMITTER_EMAIL='t@example.invalid', GIT_AUTHOR_DATE='2026-11-30T12:00:00Z',
               GIT_COMMITTER_DATE='2026-11-30T12:00:00Z')
RELEASE = '0.9b1'
INSTALLER = 'VP64-Patch-0.9b1-for-VP5.5.exe'
INSTALLER_BYTES = b'MZ fake installer 0992\n'
PROFILE_BYTES = b'fake profile data 0992\n' * 8


def git(repo, *a, check=True):
    r = subprocess.run(['git', '-C', str(repo)] + [str(x) for x in a], capture_output=True, text=True, env=GIT_ENV)
    if check and r.returncode != 0:
        raise AssertionError(f'git {a}: {r.stderr}')
    return r.stdout.strip()


def put(root: Path, rel: str, text: str):
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(text.encode('utf-8'))


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


class Fixture:
    """fork: base -> pin (branch dllpin) -> export (64bit/ added; branch x64, tag export/x64-<rev7>); clone of it;
    out/ (installer + build-record.json); rel/ (release.json, the assets, SHA256SUMS.txt)."""

    def __init__(self, root: Path, with_installer_folder=True):
        self.root = root
        self.fork = root / 'fork'
        self.fork.mkdir()
        git(self.fork, 'init', '-q', '-b', 'base')
        git(self.fork, 'config', 'core.autocrlf', 'false')
        git(self.fork, 'config', 'uploadpack.allowAnySHA1InWant', 'true')   # GitHub serves commits by id
        put(self.fork, 'CvGameCoreDLL_Expansion2/CvGame.cpp', 'int game() { return 1; }\n')
        put(self.fork, 'License.rtf', 'licence\n')
        git(self.fork, 'add', '-A')
        git(self.fork, 'commit', '-q', '-m', 'base')
        self.base = git(self.fork, 'rev-parse', 'HEAD')
        git(self.fork, 'checkout', '-q', '-b', 'dllpin')
        put(self.fork, 'CvGameCoreDLL_Expansion2/CvGame.cpp', 'int game() { return 64; }\n')
        git(self.fork, 'commit', '-q', '-am', 'x64 changes')
        self.pin = git(self.fork, 'rev-parse', 'HEAD')
        self.profile = f'vp64-{self.pin[:9]}.profdata'
        git(self.fork, 'checkout', '-q', '-b', 'x64')
        for d in ('server', 'proxy', 'ipc', 'shell'):
            put(self.fork, f'64bit/{d}/README.md', f'{d}\n')
        put(self.fork, '64bit/tools/x64-dll/build.py', 'print(1)\n')
        if with_installer_folder:
            put(self.fork, '64bit/tools/installer/build_installer.py', 'print(2)\n')
        put(self.fork, '64bit/deps/dll.lock',
            f'# lock\nbranch      = dllpin\ncommit      = {self.pin}\n'
            f'profile      = sha256 {sha(PROFILE_BYTES)} bytes {len(PROFILE_BYTES)} pin {self.pin} name {self.profile}\n'
            f'             trained later\n# release-old\ncommit      = {self.base}\n')
        put(self.fork, '64bit/tools/x64-dll/pgo/pgo.lock',
            f'# pgo\npin          = {self.pin}\nprofile      = {self.profile}\nsha256       = {sha(PROFILE_BYTES)}\n'
            f'bytes        = {len(PROFILE_BYTES)}\n')
        git(self.fork, 'add', '-A')
        git(self.fork, 'commit', '-q', '-m', 'Update the 64bit folder')
        self.export = git(self.fork, 'rev-parse', 'HEAD')
        self.tag = f'export/x64-{"abcdef0"}'
        git(self.fork, 'tag', self.tag)
        put(self.fork, '64bit/README.md', 'later\n')
        git(self.fork, 'add', '-A')
        git(self.fork, 'commit', '-q', '-m', 'later on x64')
        git(self.fork, 'checkout', '-q', 'base')

        self.clone = root / 'clone'
        subprocess.run(['git', 'clone', '-q', '--no-checkout', str(self.fork), str(self.clone)], check=True,
                       capture_output=True, env=GIT_ENV)

        self.out = root / 'out'
        self.out.mkdir()
        self.installer = self.out / INSTALLER
        self.installer.write_bytes(INSTALLER_BYTES)
        self.record = {
            'release': RELEASE, 'exe': {'file': INSTALLER, 'sha256': sha(INSTALLER_BYTES), 'size': len(INSTALLER_BYTES)},
            'source': {'repo': 'https://example.invalid/fork', 'branch': 'x64', 'tag': self.tag, 'dll_commit': self.pin},
            'works': {'std': {'x64_commit': self.pin}, 'm43': {'x64_commit': self.pin}}}
        self.write_record()

        self.rel = root / 'rel'
        self.rel.mkdir()
        (self.rel / INSTALLER).write_bytes(INSTALLER_BYTES)
        (self.rel / self.profile).write_bytes(PROFILE_BYTES)
        self.sums = {INSTALLER: sha(INSTALLER_BYTES), self.profile: sha(PROFILE_BYTES)}
        self.write_sums()
        self.body = f'Notes.\n\n**Build source:** the tag `{self.tag}`.\n'
        self.assets = [INSTALLER, self.profile, pc.SUMS]
        self.write_release()

    def write_record(self):
        (self.out / 'build-record.json').write_text(json.dumps(self.record, indent=1), encoding='utf-8')

    def write_sums(self):
        (self.rel / pc.SUMS).write_text(''.join(f'{h}  {n}\n' for n, h in self.sums.items()), encoding='ascii')

    def write_release(self, draft=True):
        assets = [{'name': n, 'size': (self.rel / n).stat().st_size if (self.rel / n).is_file() else 0}
                  for n in self.assets]
        (self.rel / 'release.json').write_text(json.dumps({'tagName': RELEASE, 'isDraft': draft, 'body': self.body,
                                                            'assets': assets}), encoding='utf-8')

    def run(self, *extra, offline=True):
        argv = [RELEASE, '--installer', str(self.installer), '--clone', str(self.clone), '--release-dir', str(self.rel)]
        argv += ['--offline'] if offline else ['--fork', str(self.fork)]
        buf = io.StringIO()
        rc = pc.run(argv + list(extra), out=buf)
        return rc, buf.getvalue()


def lines(out, kind):
    return {ln.split(':')[0].split(' ', 1)[1] for ln in out.splitlines() if ln.startswith(kind + ' ')}


class Base(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory(prefix='t0992-')
        self.addCleanup(self._tmp.cleanup)
        self.f = Fixture(Path(self._tmp.name))


ALL = {'record', 'installer-asset', 'tag-on-fork', 'pin-on-fork', 'tag-tree', 'tag-on-branch', 'sums', 'profile', 'body'}


class Passing(Base):
    def test_offline_all_pass(self):
        rc, out = self.f.run()
        self.assertEqual(rc, 0, out)
        self.assertEqual(lines(out, 'PASS'), ALL, out)
        self.assertEqual(lines(out, 'FAIL'), set(), out)
        self.assertNotIn('WARN', out)
        self.assertIn('RESULT PASS', out)
        self.assertIn('DRAFT', out)

    def test_online_by_local_path_all_pass_and_only_private_refs_written(self):
        before = git(self.f.clone, 'for-each-ref', '--format=%(refname) %(objectname)')
        rc, out = self.f.run(offline=False)
        self.assertEqual(rc, 0, out)
        self.assertEqual(lines(out, 'PASS'), ALL, out)
        self.assertIn('the fork serves it by its id', out)
        after = git(self.f.clone, 'for-each-ref', '--format=%(refname) %(objectname)')
        added = set(after.splitlines()) - set(before.splitlines())
        self.assertTrue(added)
        self.assertTrue(all(r.startswith(pc.REF_NS + '/') for r in added), added)
        self.assertEqual(set(before.splitlines()) - set(after.splitlines()), set())

    def test_digest_stands_in_for_a_missing_file(self):
        rel = self.f.rel
        items = [{'name': INSTALLER, 'size': len(INSTALLER_BYTES), 'digest': 'sha256:' + sha(INSTALLER_BYTES)},
                 {'name': self.f.profile, 'size': len(PROFILE_BYTES), 'digest': 'sha256:' + sha(PROFILE_BYTES)},
                 {'name': pc.SUMS, 'size': 1}]
        (rel / INSTALLER).unlink()
        (rel / self.f.profile).unlink()
        (rel / 'release.json').write_text(json.dumps({'tagName': RELEASE, 'isDraft': False, 'body': self.f.body,
                                                      'assets': items}), encoding='utf-8')
        rc, out = self.f.run()
        self.assertEqual(rc, 0, out)
        self.assertIn('published', out)

    def test_notice_folder_missing_is_a_warning_only(self):
        tmp = tempfile.TemporaryDirectory(prefix='t0992b-')
        self.addCleanup(tmp.cleanup)
        f = Fixture(Path(tmp.name), with_installer_folder=False)
        rc, out = f.run()
        self.assertEqual(rc, 0, out)
        self.assertIn('WARN notice-paths:', out)
        self.assertIn('64bit/tools/installer/', out)


class TheH3Fault(Base):
    """2026-11-30: the installer named export/x64-76216dd, which had never been pushed."""

    def test_tag_not_pushed_offline(self):
        git(self.f.clone, 'tag', '-d', self.f.tag)
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'tag-on-fork', 'tag-tree', 'tag-on-branch', 'profile'}, out)
        self.assertIn('push the export commit and its tag first', out)
        self.assertIn('keep 0.9b1 a draft', out)

    def test_tag_not_pushed_online(self):
        git(self.f.fork, 'tag', '-d', self.f.tag)
        rc, out = self.f.run(offline=False)
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL tag-on-fork', out)

    def test_branch_does_not_contain_the_tag(self):
        git(self.f.fork, 'branch', '-f', 'x64', self.f.pin)
        rc, out = self.f.run(offline=False)
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'tag-on-branch'}, out)

    def test_branch_option_names_the_release_branch(self):
        rc, out = self.f.run('--branch', 'master', offline=False)
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL tag-on-branch: the branch master is not on the fork', out)
        git(self.f.fork, 'branch', 'master', 'x64')
        rc, out = self.f.run('--branch', 'master', offline=False)
        self.assertEqual(rc, 0, out)


class TreeAndPin(Base):
    def test_record_names_another_pin(self):
        self.f.record['source']['dll_commit'] = self.f.base
        for w in self.f.record['works'].values():
            w['x64_commit'] = self.f.base
        self.f.write_record()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL tag-tree', out)
        self.assertIn("the tree is not the pin's: CvGameCoreDLL_Expansion2", out)
        self.assertIn('deps/dll.lock pins', out)
        self.assertIn('FAIL profile: pgo.lock is for', out)

    def test_pin_only_in_a_local_branch_is_not_public(self):
        git(self.f.clone, 'checkout', '-q', '-b', 'local', 'origin/base')
        put(self.f.clone, 'x.txt', 'x\n')
        git(self.f.clone, 'add', 'x.txt')
        git(self.f.clone, 'commit', '-q', '-m', 'local only')
        local = git(self.f.clone, 'rev-parse', 'HEAD')
        self.f.record['source']['dll_commit'] = local
        for w in self.f.record['works'].values():
            w['x64_commit'] = local
        self.f.write_record()
        rc, out = self.f.run()
        self.assertIn('FAIL pin-on-fork', out)
        rc, out = self.f.run(offline=False)
        self.assertIn('FAIL pin-on-fork', out)
        self.assertEqual(rc, 1)

    def test_missing_build_path(self):
        git(self.f.fork, 'checkout', '-q', 'x64')
        git(self.f.fork, 'rm', '-q', '-r', '64bit/ipc')
        git(self.f.fork, 'commit', '-q', '-m', 'drop ipc')
        git(self.f.fork, 'tag', '-f', self.f.tag)
        git(self.f.fork, 'checkout', '-q', 'base')
        rc, out = self.f.run(offline=False)
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL tag-tree: 64bit/ lacks ipc', out)


class Assets(Base):
    def test_profile_not_attached(self):
        self.f.assets.remove(self.f.profile)
        (self.f.rel / self.f.profile).unlink()
        del self.f.sums[self.f.profile]
        self.f.write_sums()
        self.f.write_release()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'profile'}, out)
        self.assertIn('is not a release asset (D338', out)

    def test_profile_with_other_bytes(self):
        (self.f.rel / self.f.profile).write_bytes(b'another profile')
        self.f.write_release()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'profile', 'sums'}, out)

    def test_sums_misses_an_asset(self):
        del self.f.sums[INSTALLER]
        self.f.write_sums()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'sums'}, out)
        self.assertIn(f'no line for {INSTALLER}', out)

    def test_sums_names_a_file_that_is_no_asset_and_a_bad_line(self):
        (self.f.rel / pc.SUMS).write_text((self.f.rel / pc.SUMS).read_text() + f'{"0" * 64}  ghost.bin\nrubbish\n')
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('names ghost.bin, not an asset', out)
        self.assertIn('line 4 is not', out)

    def test_sums_not_attached(self):
        self.f.assets.remove(pc.SUMS)
        self.f.write_release()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'sums', 'profile'}, out)

    def test_installer_not_attached_or_other_bytes(self):
        (self.f.rel / INSTALLER).write_bytes(b'MZ other')
        self.f.sums[INSTALLER] = sha(b'MZ other')
        self.f.write_sums()
        rc, out = self.f.run()
        self.assertEqual(lines(out, 'FAIL'), {'installer-asset'}, out)
        self.f.assets.remove(INSTALLER)
        (self.f.rel / INSTALLER).unlink()
        del self.f.sums[INSTALLER]
        self.f.write_sums()
        self.f.write_release()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn(f'the release has no asset {INSTALLER}', out)

    def test_body_without_the_tag(self):
        self.f.body = 'Notes only.\n'
        self.f.write_release()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertEqual(lines(out, 'FAIL'), {'body'}, out)
        self.assertIn('keep 0.9b1 a draft', out)
        self.f.write_release(draft=False)
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('0.9b1 is already public: fix it on the fork', out)


class Record(Base):
    def test_record_of_another_installer(self):
        self.f.installer.write_bytes(b'MZ rebuilt')
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL record:', out)
        self.assertIn("is not the installer's", out)

    def test_record_with_a_commit_not_a_tag(self):
        src = self.f.record['source']
        del src['tag']
        src['commit'] = self.f.export
        self.f.write_record()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('names no export tag', out)
        self.assertIn('FAIL tag-on-fork: not checked', out)

    def test_record_of_another_release(self):
        self.f.record['release'] = '0.9b0'
        self.f.write_record()
        rc, out = self.f.run()
        self.assertIn("its release is '0.9b0'", out)
        self.assertEqual(rc, 1)

    def test_pin_from_the_works_when_no_dll_commit(self):
        self.f.record['source']['dll_commit'] = None
        self.f.write_record()
        rc, out = self.f.run()
        self.assertEqual(rc, 0, out)

    def test_works_disagree_with_dll_commit(self):
        self.f.record['works']['m43']['x64_commit'] = self.f.base
        self.f.write_record()
        rc, out = self.f.run()
        self.assertEqual(rc, 1, out)
        self.assertIn('FAIL record:', out)


class UsageErrors(Base):
    def test_offline_needs_release_dir(self):
        buf = io.StringIO()
        rc = pc.run([RELEASE, '--installer', str(self.f.installer), '--clone', str(self.f.clone), '--offline'], out=buf)
        self.assertEqual(rc, 2, buf.getvalue())

    def test_clone_must_be_a_repository(self):
        buf = io.StringIO()
        rc = pc.run([RELEASE, '--installer', str(self.f.installer), '--clone', str(self.f.out), '--offline',
                     '--release-dir', str(self.f.rel)], out=buf)
        self.assertEqual(rc, 2, buf.getvalue())

    def test_no_record(self):
        (self.f.out / 'build-record.json').unlink()
        rc, out = self.f.run()
        self.assertEqual(rc, 2, out)
        self.assertIn('give --record', out)

    def test_online_release_needs_a_github_fork_or_release_dir(self):
        buf = io.StringIO()
        rc = pc.run([RELEASE, '--installer', str(self.f.installer), '--clone', str(self.f.clone), '--fork',
                     str(self.f.fork)], out=buf)
        self.assertEqual(rc, 2, buf.getvalue())
        self.assertIn('not a github.com address', buf.getvalue())


class Helpers(unittest.TestCase):
    def test_parse_lock_first_key_wins_and_skips_continuations(self):
        d = pc.parse_lock('# c\ncommit = a\n  more = x\ncommit = b\nprofile-file = <p>/f\n')
        self.assertEqual(d, {'commit': 'a', 'profile-file': '<p>/f'})

    def test_parse_profile_line(self):
        p = pc.parse_profile_line('sha256 ab bytes 3 pin cd name vp64-x.profdata')
        self.assertEqual(p, {'sha256': 'ab', 'bytes': '3', 'pin': 'cd', 'name': 'vp64-x.profdata'})

    def test_parse_sums_forms(self):
        h = 'A' * 64
        sums, bad = pc.parse_sums(f'{h}  a.exe\r\n{h.lower()} *b.bin\n\n{h}  a.exe\nxx\n')
        self.assertEqual(sums, {'a.exe': 'a' * 64, 'b.bin': 'a' * 64})
        self.assertEqual(len(bad), 2)

    def test_digest(self):
        self.assertEqual(pc.digest_sha256({'digest': 'sha256:' + 'b' * 64}), 'b' * 64)
        self.assertIsNone(pc.digest_sha256({'digest': 'md5:00'}))
        self.assertIsNone(pc.digest_sha256({}))


class GhPath(unittest.TestCase):
    """release_from_gh with gh replaced: view gives the JSON, download writes SHA256SUMS.txt and digest-less assets."""

    def test_view_and_download(self):
        calls = []
        tmp = tempfile.TemporaryDirectory(prefix='t0992g-')
        self.addCleanup(tmp.cleanup)
        d = Path(tmp.name)
        view = {'tagName': RELEASE, 'isDraft': True, 'body': 'b', 'assets': [
            {'name': 'a.exe', 'size': 3, 'digest': 'sha256:' + 'c' * 64},
            {'name': 'p.profdata', 'size': 2},
            {'name': pc.SUMS, 'size': 10, 'digest': 'sha256:' + 'd' * 64}]}

        def fake(gh, args):
            calls.append(args)
            if args[:2] == ['release', 'view']:
                return subprocess.CompletedProcess(args, 0, json.dumps(view), '')
            name = args[args.index('--pattern') + 1]
            (d / name).write_bytes(b'pp' if name == 'p.profdata' else f'{"c" * 64}  a.exe\n'.encode())
            return subprocess.CompletedProcess(args, 0, '', '')

        old = pc.run_gh
        pc.run_gh = fake
        try:
            rel = pc.release_from_gh('gh', 'owner/repo', RELEASE, d)
        finally:
            pc.run_gh = old
        self.assertTrue(rel.is_draft)
        self.assertEqual(rel.assets['a.exe']['sha256'], 'c' * 64)
        self.assertEqual(rel.assets['p.profdata']['sha256'], sha(b'pp'))
        self.assertIn('a.exe', rel.sums_text)
        downloaded = sorted(a[a.index('--pattern') + 1] for a in calls if a[1] == 'download')
        self.assertEqual(downloaded, [pc.SUMS, 'p.profdata'])
        self.assertIn('--repo', calls[0])


if __name__ == '__main__':
    unittest.main()
