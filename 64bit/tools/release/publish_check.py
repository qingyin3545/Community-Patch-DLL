#!/usr/bin/env python3
"""Read-only check that a VP64 release can go public (ticket 0992): its full build source and build inputs are on the
fork before anyone can download the installer.

    python -I tools/release/publish_check.py <release> --installer <exe> [--record <build-record.json>]
        [--fork URL] [--clone DIR] [--branch NAME] [--release-dir DIR] [--offline] [--gh gh]

<release> is the GitHub release's tag on the fork (for example 0.1b5h3). The installer's build record (default:
build-record.json beside the installer, as tools/installer/build_installer.py writes it) gives the source tag the
installer's notice names (`source.tag`, export/x64-<rev7>), the branch the notice names (`source.branch`) and the x64 DLL
pin (`source.dll_commit`, else the works' `x64_commit`). The record counts only when its `exe.sha256` is the installer's.

Checks (one PASS or FAIL line each; exit 0 only when every check passes, 1 when one fails, 2 on a usage error):

  record          the record belongs to this installer and this release, names an export tag and one pin
  installer-asset the release has the installer as an asset, byte-equal (by SHA-256) to the file given
  tag-on-fork     the export tag exists on the fork
  pin-on-fork     the pin commit can be fetched from the fork (offline: the clone's fork refs contain it)
  tag-tree        the tag's tree has 64bit/ with the build folders and files, and the DLL source; outside 64bit/ it is
                  exactly the pin's tree; 64bit/deps/dll.lock's `commit` is the pin (a WARN line, not a failure, names
                  a folder the installer's notice names that the tag lacks: 64bit/tools/installer/, NOTICE_ONLY_IN_PART)
  tag-on-branch   the branch (default: the record's source.branch, x64; master once the fork's master is the release
                  branch) contains the tag's commit
  profile         64bit/tools/x64-dll/pgo/pgo.lock at the tag is for the pin; its profile (vp64-<pin9>.profdata) is a
                  release asset with the lock's SHA-256 and size and is in SHA256SUMS.txt with that SHA-256; the
                  `profile` line of 64bit/deps/dll.lock, when present, names the same SHA-256
  sums            SHA256SUMS.txt is an asset, has a matching line for every other asset and names no file that is not one
  body            the release body names the source tag

Where the facts come from:
  fork    online (default): `git ls-remote` on --fork (default: the release setting fork_url) for the tag and branch,
          then `git fetch` of the tag, the branch and the pin into the local clone --clone under refs/publish-check/
          only (no branch, tag or remote-tracking ref of the clone is touched). --offline: the clone alone stands for
          the fork (tags in refs/tags/, branches in refs/remotes/origin/ or refs/heads/); nothing is fetched.
  release online (default): `gh release view` and `gh release download` (SHA256SUMS.txt, and an asset whose digest
          GitHub does not give) on the fork's repository; drafts included. --release-dir DIR (required with
          --offline): DIR/release.json in `gh release view --json tagName,isDraft,body,assets` form, and the asset
          files in DIR (a file's own SHA-256 is used where it is there, else the asset's `digest`).

Nothing is ever pushed, published, uploaded or deleted. The order of a release (research/06-tooling-and-workflows/
release-builds.md section 15): push the export commit and its tag, attach the assets to the DRAFT release, run this
check, and publish only when it exits 0.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent

EXPORT_TAG_RE = re.compile(r'^export/x64-[0-9a-f]{7}$')
SHA40_RE = re.compile(r'^[0-9a-f]{40}$')
SHA256_RE = re.compile(r'^[0-9a-f]{64}$')
SUMS_LINE_RE = re.compile(r'^([0-9a-fA-F]{64}) [ *](.+)$')
LOCK_LINE_RE = re.compile(r'^([a-z][a-z0-9-]*)\s*=\s*(.*?)\s*$')
GITHUB_RE = re.compile(r'^https://github\.com/([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\.git)?/?$')

SUMS = 'SHA256SUMS.txt'
PART = '64bit'
DLL_SOURCE = 'CvGameCoreDLL_Expansion2'
PGO_LOCK = 'tools/x64-dll/pgo/pgo.lock'        # under 64bit/
DLL_LOCK = 'deps/dll.lock'                      # under 64bit/
# The build folders the installer's notice names (tools/installer/notices.py) and the two lock files of the DLL build.
REQUIRED_IN_PART = ('server', 'proxy', 'ipc', 'shell', 'tools/x64-dll', DLL_LOCK, PGO_LOCK)
# Named by the notice too, but no export has carried it (tools/export/allowlist.txt has no tools/installer/ line; found
# by this check on 0.1b5h3, 2026-11-30): a WARN line until the MC rules (export it, or drop it from the notice), then
# it moves into REQUIRED_IN_PART.
NOTICE_ONLY_IN_PART = ('tools/installer',)
REF_NS = 'refs/publish-check'


class Usage(Exception):
    """A usage or setup error: exit 2, nothing checked."""


# ------------------------------------------------------------------------------------------------- small helpers

def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def parse_lock(text: str) -> dict:
    """`key = value` lines of a lock file at column 0; the first line of a key wins (later sections such as
    release-old repeat keys); comment and continuation lines are skipped."""
    out = {}
    for line in text.splitlines():
        if not line or line[0] in '#; \t':
            continue
        m = LOCK_LINE_RE.match(line)
        if m and m.group(1) not in out:
            out[m.group(1)] = m.group(2)
    return out


def parse_profile_line(value: str) -> dict:
    """deps/dll.lock's `profile = sha256 <hex> bytes <n> pin <sha> name <file>` as a dict."""
    words = value.split()
    return {words[i]: words[i + 1] for i in range(0, len(words) - 1, 2)}


def parse_sums(text: str):
    """({name: sha256}, [bad lines]) of a sha256sum-format file."""
    sums, bad = {}, []
    for n, line in enumerate(text.splitlines(), 1):
        if not line.strip():
            continue
        m = SUMS_LINE_RE.match(line.rstrip('\r'))
        if not m:
            bad.append(f'line {n} is not "<sha256>  <name>"')
            continue
        name = m.group(2).strip()
        if name in sums:
            bad.append(f'line {n} names {name} a second time')
            continue
        sums[name] = m.group(1).lower()
    return sums, bad


def _rmtree(p: Path):
    """Remove a folder git wrote (its pack files are read-only on Windows)."""
    def unlock(func, path, _exc):
        try:
            os.chmod(path, stat.S_IWRITE)
            func(path)
        except OSError:
            pass
    shutil.rmtree(p, onerror=unlock)


def digest_sha256(asset: dict):
    d = asset.get('digest') or ''
    if d.startswith('sha256:') and SHA256_RE.match(d[7:].lower()):
        return d[7:].lower()
    return None


class Report:
    def __init__(self, out=None):
        self.rows = []
        self.out = out or sys.stdout

    def add(self, ok: bool, check: str, text: str):
        self.rows.append((ok, check, text))
        print(f'{"PASS" if ok else "FAIL"} {check}: {text}', file=self.out)

    def warn(self, check: str, text: str):
        print(f'WARN {check}: {text}', file=self.out)

    def passed(self) -> bool:
        return bool(self.rows) and all(ok for ok, _, _ in self.rows)


# ------------------------------------------------------------------------------------------------- the fork

class Fork:
    """The fork's refs and objects, read through a local clone. Online: refs from `git ls-remote <url>` and objects
    fetched into the clone under refs/publish-check/. Offline: the clone's own refs."""

    def __init__(self, clone: Path, url, offline: bool):
        self.clone, self.url, self.offline = clone, url, offline
        self.fetched = {}

    def git(self, *a, check=True):
        r = subprocess.run(['git', '-C', str(self.clone)] + [str(x) for x in a], capture_output=True, text=True,
                           encoding='utf-8', errors='replace')
        if check and r.returncode != 0:
            raise Usage(f'git {" ".join(str(x) for x in a[:2])} failed in the clone: {r.stderr.strip()[:300]}')
        return r

    def _remote_refs(self, *patterns) -> dict:
        r = subprocess.run(['git', 'ls-remote', str(self.url)] + list(patterns), capture_output=True, text=True,
                           encoding='utf-8', errors='replace')
        if r.returncode != 0:
            raise Usage(f'git ls-remote on the fork failed: {r.stderr.strip()[:300]}')
        refs = {}
        for line in r.stdout.splitlines():
            sha, _, ref = line.partition('\t')
            refs[ref.strip()] = sha.strip()
        return refs

    def commit_of(self, rev: str):
        r = self.git('rev-parse', '--verify', '-q', f'{rev}^{{commit}}', check=False)
        return r.stdout.strip() if r.returncode == 0 else None

    def tag(self, tag: str):
        """The commit the tag names on the fork, or None."""
        if self.offline:
            return self.commit_of(f'refs/tags/{tag}')
        refs = self._remote_refs(f'refs/tags/{tag}', f'refs/tags/{tag}^{{}}')
        remote = refs.get(f'refs/tags/{tag}^{{}}') or refs.get(f'refs/tags/{tag}')
        if not remote:
            return None
        self.git('fetch', '--no-tags', '--quiet', self.url, f'+refs/tags/{tag}:{REF_NS}/tags/{tag}')
        got = self.commit_of(f'{REF_NS}/tags/{tag}')
        if got != remote:
            raise Usage(f'the tag {tag} moved on the fork while it was fetched ({remote[:12]} -> {got})')
        return got

    def branch(self, branch: str):
        """The fork branch's tip commit, or None."""
        if self.offline:
            return self.commit_of(f'refs/remotes/origin/{branch}') or self.commit_of(f'refs/heads/{branch}')
        remote = self._remote_refs(f'refs/heads/{branch}').get(f'refs/heads/{branch}')
        if not remote:
            return None
        self.git('fetch', '--no-tags', '--quiet', self.url, f'+refs/heads/{branch}:{REF_NS}/heads/{branch}')
        got = self.commit_of(f'{REF_NS}/heads/{branch}')
        if got != remote:
            raise Usage(f'the branch {branch} moved on the fork while it was fetched ({remote[:12]} -> {got})')
        return got

    def pin_public(self, pin: str) -> tuple:
        """(on the fork, how it was decided). Online: a fetch of the commit alone (depth 1, no trees or blobs where the
        server filters) by its id from the fork into a NEW EMPTY repository, so the answer is the fork's: a fetch into
        the clone would succeed from the clone's own objects without asking the fork (found by the tests, 2026-11-30).
        GitHub serves a commit by id when the repository reaches it [I]. Offline: a fork ref of the clone
        (refs/remotes/origin/*, refs/tags/*) contains it. Then the pin is fetched into the clone (REF_NS/pin) when
        it lacks it, for the tree check."""
        if self.offline:
            if not self.commit_of(pin):
                return False, 'not in the clone'
            r = self.git('for-each-ref', '--format=%(refname)', '--contains', pin,
                         'refs/remotes/origin', 'refs/tags', check=False)
            refs = [x for x in r.stdout.split() if not x.endswith('/HEAD')]
            return bool(refs), (f'contained in {refs[0]}' if refs else 'no fork ref of the clone contains it')
        probe = Path(tempfile.mkdtemp(prefix='publish-check-probe-'))
        try:
            subprocess.run(['git', 'init', '-q', '--bare', str(probe)], capture_output=True, check=True)
            r = subprocess.run(['git', '-C', str(probe), 'fetch', '--no-tags', '--quiet', '--depth', '1',
                                '--filter=tree:0', str(self.url), pin], capture_output=True, text=True,
                               encoding='utf-8', errors='replace')
            on_fork = r.returncode == 0
            why = (r.stderr.strip().splitlines() or ['?'])[-1]
        finally:
            _rmtree(probe)
        if not on_fork:
            return False, f'the fork does not serve it by its id ({why[:200]})'
        if not self.commit_of(pin):
            self.git('fetch', '--no-tags', '--quiet', self.url, f'+{pin}:{REF_NS}/pin', check=False)
        return True, 'the fork serves it by its id'

    def is_ancestor(self, a: str, b: str) -> bool:
        return self.git('merge-base', '--is-ancestor', a, b, check=False).returncode == 0

    def top_tree(self, commit: str) -> dict:
        r = self.git('ls-tree', '-z', commit)
        out = {}
        for entry in r.stdout.split('\0'):
            if entry:
                meta, _, name = entry.partition('\t')
                out[name] = meta
        return out

    def exists(self, commit: str, path: str) -> bool:
        return self.git('cat-file', '-e', f'{commit}:{path}', check=False).returncode == 0

    def show(self, commit: str, path: str):
        r = self.git('show', f'{commit}:{path}', check=False)
        return r.stdout if r.returncode == 0 else None


# ------------------------------------------------------------------------------------------------- the release

class Release:
    def __init__(self, tag_name, is_draft, body, assets, sums_text):
        self.tag_name, self.is_draft, self.body = tag_name, is_draft, body or ''
        self.assets = assets            # {name: {'size': int|None, 'sha256': str|None}}
        self.sums_text = sums_text      # None when SHA256SUMS.txt is not an asset or could not be read


def _assets_from_json(items, files_dir: Path = None) -> dict:
    out = {}
    for a in items or []:
        name = a.get('name')
        if not name:
            continue
        sha = None
        if files_dir is not None and (files_dir / name).is_file():
            sha = sha256_file(files_dir / name)
        out[name] = {'size': a.get('size'), 'sha256': sha or digest_sha256(a)}
    return out


def release_from_dir(d: Path, name: str) -> Release:
    j = d / 'release.json'
    if not j.is_file():
        raise Usage(f'--release-dir: no release.json in the folder (gh release view {name} --json '
                    'tagName,isDraft,body,assets > release.json)')
    try:
        rel = json.loads(j.read_text(encoding='utf-8'))
    except ValueError as e:
        raise Usage(f'--release-dir: release.json is not JSON ({e})')
    assets = _assets_from_json(rel.get('assets'), d)
    sums = (d / SUMS).read_text(encoding='utf-8', errors='replace') if (SUMS in assets and (d / SUMS).is_file()) else None
    return Release(rel.get('tagName', name), bool(rel.get('isDraft')), rel.get('body'), assets, sums)


def run_gh(gh: str, args: list) -> subprocess.CompletedProcess:
    return subprocess.run([gh] + args, capture_output=True, text=True, encoding='utf-8', errors='replace')


def release_from_gh(gh: str, repo: str, name: str, tmp: Path) -> Release:
    r = run_gh(gh, ['release', 'view', name, '--repo', repo, '--json', 'tagName,isDraft,body,assets'])
    if r.returncode != 0:
        raise Usage(f'gh release view {name} failed: {r.stderr.strip()[:300]}')
    try:
        rel = json.loads(r.stdout)
    except ValueError as e:
        raise Usage(f'gh release view {name}: no JSON ({e})')
    items = rel.get('assets') or []
    wanted = [a['name'] for a in items if a.get('name') and (a['name'] == SUMS or not digest_sha256(a))]
    for w in wanted:
        d = run_gh(gh, ['release', 'download', name, '--repo', repo, '--pattern', w, '--dir', str(tmp), '--clobber'])
        if d.returncode != 0:
            raise Usage(f'gh release download {name} --pattern {w} failed: {d.stderr.strip()[:300]}')
    assets = _assets_from_json(items, tmp)
    sums = (tmp / SUMS).read_text(encoding='utf-8', errors='replace') if (tmp / SUMS).is_file() else None
    return Release(rel.get('tagName', name), bool(rel.get('isDraft')), rel.get('body'), assets, sums)


# ------------------------------------------------------------------------------------------------- the checks

def read_record(path: Path) -> dict:
    if not path.is_file():
        raise Usage(f'no build record at {path.name} beside the installer (give --record)')
    try:
        return json.loads(path.read_text(encoding='utf-8'))
    except ValueError as e:
        raise Usage(f'the build record is not JSON ({e})')


def check_record(rep: Report, name: str, installer: Path, inst_sha: str, record: dict):
    """(tag, pin, branch) from the record, or (None, None, None) after a FAIL line."""
    problems = []
    exe = record.get('exe') or {}
    if exe.get('sha256') != inst_sha:
        problems.append(f'its exe.sha256 {str(exe.get("sha256"))[:12]} is not the installer\'s {inst_sha[:12]}')
    if exe.get('file') and exe.get('file') != installer.name:
        problems.append(f'its exe.file {exe.get("file")} is not {installer.name}')
    if record.get('release') != name:
        problems.append(f'its release is {record.get("release")!r}, not {name!r}')
    src = record.get('source') or {}
    tag = src.get('tag')
    if not tag:
        problems.append('its source names no export tag (built with --source-commit or as a test build; a release '
                        'names --source-tag export/x64-<rev7>)')
    elif not EXPORT_TAG_RE.match(tag):
        problems.append(f'its source tag {tag!r} is not export/x64-<rev7>')
    pins = {w.get('x64_commit') for w in (record.get('works') or {}).values() if isinstance(w, dict)} - {None}
    pin = src.get('dll_commit') or (next(iter(pins)) if len(pins) == 1 else None)
    if not pin or not SHA40_RE.match(pin):
        problems.append(f'no single x64 pin (source.dll_commit {src.get("dll_commit")!r}, works {sorted(pins)})')
    elif pins and pins != {pin}:
        problems.append(f'source.dll_commit {pin[:12]} differs from the works\' x64_commit {sorted(p[:12] for p in pins)}')
    if problems:
        rep.add(False, 'record', '; '.join(problems))
        return None, None, None
    branch = src.get('branch') or 'x64'
    rep.add(True, 'record', f'{installer.name} {inst_sha[:12]}, release {name}, source tag {tag}, branch {branch}, '
                            f'pin {pin[:12]}')
    return tag, pin, branch


def check_installer_asset(rep: Report, rel: Release, installer: Path, inst_sha: str):
    a = rel.assets.get(installer.name)
    if not a:
        rep.add(False, 'installer-asset', f'the release has no asset {installer.name}')
    elif a['sha256'] != inst_sha:
        rep.add(False, 'installer-asset', f'the asset {installer.name} is {str(a["sha256"])[:12]}, the installer given '
                                          f'is {inst_sha[:12]}')
    else:
        rep.add(True, 'installer-asset', f'{installer.name} attached, SHA-256 {inst_sha[:12]}')


def check_fork(rep: Report, fork: Fork, tag: str, pin: str, branch: str):
    """The checks of the build source on the fork; returns the tag's commit (None when the tag is missing)."""
    tc = fork.tag(tag)
    if not tc:
        rep.add(False, 'tag-on-fork', f'the tag {tag} is not on the fork (push the export commit and its tag first)')
    else:
        rep.add(True, 'tag-on-fork', f'{tag} -> {tc[:12]}')

    public, how = fork.pin_public(pin)
    rep.add(public, 'pin-on-fork', f'the x64 pin {pin[:12]}: {how}')

    if tc:
        problems = []
        tree = fork.top_tree(tc)
        if PART not in tree or ' tree ' not in tree[PART]:
            problems.append(f'no {PART}/ folder')
        else:
            missing = [p for p in REQUIRED_IN_PART if not fork.exists(tc, f'{PART}/{p}')]
            if missing:
                problems.append(f'{PART}/ lacks {", ".join(missing)}')
        if DLL_SOURCE not in tree:
            problems.append(f'no DLL source folder {DLL_SOURCE}/')
        if fork.commit_of(pin):
            ptree = fork.top_tree(pin)
            rest = {k: v for k, v in tree.items() if k != PART}
            differ = sorted(n for n in set(rest) | set(ptree) if rest.get(n) != ptree.get(n))
            if differ:
                shown = ', '.join(differ[:5]) + (f' (+{len(differ) - 5})' if len(differ) > 5 else '')
                problems.append(f'outside {PART}/ the tree is not the pin\'s: {shown}')
        else:
            problems.append(f'the pin {pin[:12]} is not in the clone, so the DLL source cannot be compared')
        dll_lock = fork.show(tc, f'{PART}/{DLL_LOCK}')
        if dll_lock is not None:
            lc = parse_lock(dll_lock).get('commit')
            if lc != pin:
                problems.append(f'{PART}/{DLL_LOCK} pins {str(lc)[:12]}, the release names {pin[:12]}')
        absent = [p for p in NOTICE_ONLY_IN_PART if PART in tree and not fork.exists(tc, f'{PART}/{p}')]
        if absent:
            rep.warn('notice-paths', f'the installer notice names {PART}/{", ".join(absent)}/, the tag has none '
                                     '(not a failure until the MC rules: tools/export/allowlist.txt or the notice)')
        if problems:
            rep.add(False, 'tag-tree', '; '.join(problems))
        else:
            rep.add(True, 'tag-tree', f'{PART}/ with {len(REQUIRED_IN_PART)} build paths; outside it the pin '
                                      f'{pin[:12]}\'s tree exactly ({len(tree) - 1} entries); {DLL_LOCK} pins it')
    else:
        rep.add(False, 'tag-tree', 'not checked: the tag is missing')

    bc = fork.branch(branch)
    if not bc:
        rep.add(False, 'tag-on-branch', f'the branch {branch} is not on the fork')
    elif tc and fork.is_ancestor(tc, bc):
        rep.add(True, 'tag-on-branch', f'{branch} {bc[:12]} contains {tag}')
    elif tc:
        rep.add(False, 'tag-on-branch', f'{branch} {bc[:12]} does not contain {tag} {tc[:12]} (push the export to '
                                        f'{branch})')
    else:
        rep.add(False, 'tag-on-branch', f'{branch} {bc[:12]}: nothing to contain (the tag is missing)')
    return tc


def check_profile(rep: Report, fork: Fork, tc, pin, rel: Release, sums: dict):
    if not tc:
        rep.add(False, 'profile', f'no tag, so no {PART}/{PGO_LOCK} to read')
        return
    text = fork.show(tc, f'{PART}/{PGO_LOCK}')
    if text is None:
        rep.add(False, 'profile', f'the tag has no {PART}/{PGO_LOCK}')
        return
    lock = parse_lock(text)
    lpin, lname, lsha, lbytes = lock.get('pin'), lock.get('profile'), (lock.get('sha256') or '').lower(), lock.get('bytes')
    problems = []
    if lpin != pin:
        problems.append(f'pgo.lock is for {str(lpin)[:12]}, the release\'s pin is {pin[:12]}')
    if not lname or not SHA256_RE.match(lsha):
        rep.add(False, 'profile', '; '.join(problems + ['pgo.lock has no profile name and SHA-256']))
        return
    a = rel.assets.get(lname)
    if not a:
        problems.append(f'{lname} is not a release asset (D338: attach it)')
    else:
        if a['sha256'] != lsha:
            problems.append(f'the asset {lname} is {str(a["sha256"])[:12]}, pgo.lock says {lsha[:12]}')
        if lbytes and a.get('size') is not None and str(a['size']) != str(lbytes):
            problems.append(f'the asset {lname} has {a["size"]} bytes, pgo.lock says {lbytes}')
    if sums.get(lname) != lsha:
        problems.append(f'{SUMS} ' + (f'gives {lname} {sums[lname][:12]}' if lname in sums else f'has no line for {lname}'))
    dll_lock = fork.show(tc, f'{PART}/{DLL_LOCK}')
    prof = parse_lock(dll_lock).get('profile') if dll_lock else None
    if prof:
        p = parse_profile_line(prof)
        if (p.get('sha256') or '').lower() != lsha:
            problems.append(f'{DLL_LOCK}\'s profile line names {str(p.get("sha256"))[:12]}, pgo.lock {lsha[:12]}')
    if problems:
        rep.add(False, 'profile', '; '.join(problems))
    else:
        rep.add(True, 'profile', f'{lname} {lsha[:12]} ({lbytes} B) for pin {pin[:12]}: attached, in {SUMS}'
                                 + (f', {DLL_LOCK} agrees' if prof else ''))


def check_sums(rep: Report, rel: Release) -> dict:
    if SUMS not in rel.assets:
        rep.add(False, 'sums', f'{SUMS} is not a release asset')
        return {}
    if rel.sums_text is None:
        rep.add(False, 'sums', f'{SUMS} could not be read')
        return {}
    sums, bad = parse_sums(rel.sums_text)
    problems = list(bad)
    others = sorted(n for n in rel.assets if n != SUMS)
    for n in others:
        sha = rel.assets[n]['sha256']
        if n not in sums:
            problems.append(f'no line for {n}')
        elif not sha:
            problems.append(f'{n}: no SHA-256 known for the asset (no digest, not downloaded)')
        elif sums[n] != sha:
            problems.append(f'{n}: {SUMS} says {sums[n][:12]}, the asset is {sha[:12]}')
    extra = sorted(set(sums) - set(rel.assets))
    if extra:
        problems.append(f'names {", ".join(extra)}, not an asset')
    if problems:
        rep.add(False, 'sums', '; '.join(problems))
    else:
        rep.add(True, 'sums', f'{len(others)} assets, each with its SHA-256 ({", ".join(others)})')
    return sums


def check_body(rep: Report, rel: Release, tag):
    if not tag:
        rep.add(False, 'body', 'no source tag known to look for')
    elif tag in rel.body:
        rep.add(True, 'body', f'the release body names {tag}')
    else:
        rep.add(False, 'body', f'the release body does not name the source tag {tag}')


# ------------------------------------------------------------------------------------------------- main

def default_fork_url():
    sys.path.insert(0, str(HERE))
    try:
        import settings  # noqa: E402 (tools/release/settings.py: the setting fork_url, C5_FORK_URL)
        return settings.get('fork_url')
    except Exception:   # noqa: BLE001 (any failure is the same: no default)
        return None


def run(argv=None, out=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('release', help='the release\'s tag on the fork, e.g. 0.1b5h3')
    ap.add_argument('--installer', required=True, type=Path, help='the installer .exe that is (to be) attached')
    ap.add_argument('--record', type=Path, help='its build record (default: build-record.json beside the installer)')
    ap.add_argument('--fork', help='the fork\'s URL (default: the release setting fork_url)')
    ap.add_argument('--clone', type=Path, help='a local clone of the fork (online: objects are fetched into it under '
                                                f'{REF_NS}/; --offline: it stands for the fork)')
    ap.add_argument('--branch', help='the release branch that must contain the tag (default: the record\'s '
                                     'source.branch, else x64)')
    ap.add_argument('--release-dir', type=Path, help='release.json and the asset files instead of gh')
    ap.add_argument('--offline', action='store_true', help='no network: needs --clone and --release-dir')
    ap.add_argument('--gh', default='gh', help='the GitHub CLI (default gh)')
    a = ap.parse_args(argv)
    out = out or sys.stdout
    try:
        return _run(a, out)
    except Usage as e:
        print(f'USAGE {e}', file=out)
        return 2


def _run(a, out) -> int:
    if not a.installer.is_file():
        raise Usage(f'no installer file {a.installer.name}')
    if a.clone is None or not (a.clone / '.git').exists() and not (a.clone / 'HEAD').is_file():
        raise Usage('--clone: a local git clone of the fork is needed')
    if a.offline and a.release_dir is None:
        raise Usage('--offline needs --release-dir (release.json and the assets)')
    url = a.fork or default_fork_url()
    if not a.offline and not url:
        raise Usage('no --fork and the setting fork_url is not set (C5_FORK_URL)')
    rep = Report(out)
    inst_sha = sha256_file(a.installer)
    record = read_record(a.record or a.installer.parent / 'build-record.json')
    print(f'publish_check {a.release}: {"offline (the clone stands for the fork)" if a.offline else "online"}',
          file=out)
    tag, pin, rbranch = check_record(rep, a.release, a.installer, inst_sha, record)
    branch = a.branch or rbranch or 'x64'

    with tempfile.TemporaryDirectory(prefix='publish-check-') as tmp:
        if a.release_dir is not None:
            rel = release_from_dir(a.release_dir, a.release)
        else:
            m = GITHUB_RE.match(str(url))
            if not m:
                raise Usage('the fork is not a github.com address: give --release-dir')
            rel = release_from_gh(a.gh, f'{m.group(1)}/{m.group(2)}', a.release, Path(tmp))
        print(f'release {rel.tag_name}: {"DRAFT" if rel.is_draft else "published"}, {len(rel.assets)} assets',
              file=out)
        check_installer_asset(rep, rel, a.installer, inst_sha)
        fork = Fork(a.clone, url, a.offline)
        tc = check_fork(rep, fork, tag, pin, branch) if tag and pin else None
        if not (tag and pin):
            for c in ('tag-on-fork', 'pin-on-fork', 'tag-tree', 'tag-on-branch'):
                rep.add(False, c, 'not checked: the record gives no tag and pin')
        sums = check_sums(rep, rel)
        if pin:
            check_profile(rep, fork, tc, pin, rel, sums)
        else:
            rep.add(False, 'profile', 'not checked: no pin')
        check_body(rep, rel, tag)

    failed = sum(1 for ok, _, _ in rep.rows if not ok)
    if rep.passed():
        print(f'RESULT PASS: {len(rep.rows)} checks; '
              + (f'{a.release} may be published' if rel.is_draft else f'{a.release} is complete on the fork'), file=out)
        return 0
    print(f'RESULT FAIL: {failed} of {len(rep.rows)} checks failed; '
          + (f'keep {a.release} a draft' if rel.is_draft else f'{a.release} is already public: fix it on the fork'),
          file=out)
    return 1


if __name__ == '__main__':
    sys.exit(run())
