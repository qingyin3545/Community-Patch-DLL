"""The instance-aware instruments patch of the -ia 32-bit build: which patch a DLL commit takes, and whether it applies
(ticket 0825).

One patch per DLL pin: tools/release/ia/ia-<pin>.patch, named by the pin's commit (7-40 hex digits; the project uses
9). The take's build stage (stages/build.py pick_ia_patch) takes, for the i0 commit it builds:
  1. --ia-patch FILE when given;
  2. ia-<pin>.patch whose pin IS the commit, or whose pin has the same source tree as the commit (a --carry series
     release branch whose tree equals a pin's);
  3. else the patch of the newest upstream base the commit contains (stages/build.py IA_PATCHES, issue 0310).
Whatever is picked is checked before anything is compiled: `git apply --check` on a git archive of the files the
patch touches, at the commit, as the -ia build applies it (a git archive of the whole commit, `git apply
--whitespace=nowarn`). When it does not apply, every rejected hunk is named (file, hunk number, its @@ line).

The same check by hand, before a take:

    python -I tools/release/iapatch.py --fork <clone of the DLL fork>
        checks deps/i0.lock's commit with the patch the take would pick, and every ia-<pin>.patch on its own pin
    python -I tools/release/iapatch.py --fork <clone> --commit <i0 commit> [--patch FILE]
        checks one commit (as --ia-patch FILE would, when given)

Exit 0: every patch applies; 1: a patch does not apply, or a commit has no patch; 2: usage or git error.
"""
from __future__ import annotations

import argparse
import io
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
IA_DIR = HERE / 'ia'
PATCH_RE = re.compile(r'^ia-([0-9a-f]{7,40})\.patch$')
COMMIT_RE = re.compile(r'^[0-9a-f]{7,40}$')
EXIT_OK, EXIT_FAIL, EXIT_ARGS = 0, 1, 2


class IaPatchError(Exception):
    pass


def pin_patches(ia_dir: Path | None = None) -> list:
    """[(pin prefix, Path)] of the ia-<pin>.patch files, sorted by name."""
    d = Path(ia_dir) if ia_dir else IA_DIR
    if not d.is_dir():
        return []
    out = []
    for p in sorted(d.iterdir()):
        m = PATCH_RE.match(p.name)
        if m and p.is_file():
            out.append((m.group(1), p))
    return out


def pin_of(patch: Path) -> str | None:
    """The pin prefix of an ia-<pin>.patch name, else None."""
    m = PATCH_RE.match(Path(patch).name)
    return m.group(1) if m else None


def git_in(fork, git_cmd=('git',)):
    """A git callable for `fork`: git(*args) -> stripped stdout, or None on a non-zero exit."""
    def git(*args):
        r = subprocess.run(list(git_cmd) + ['-C', str(fork)] + [str(a) for a in args], capture_output=True)
        if r.returncode != 0:
            return None
        return r.stdout.decode('utf-8', 'replace').strip()
    return git


def by_pin(commit: str, git=None, ia_dir: Path | None = None):
    """(Path, how) of the ia-<pin>.patch for `commit`: the pin is the commit, or (with `git`) has the same tree.
    (None, why) when no pin file fits. Two files for one pin: IaPatchError."""
    pins = pin_patches(ia_dir)
    exact = [(pin, p) for pin, p in pins if commit.startswith(pin)]
    if len(exact) > 1:
        raise IaPatchError(f'{len(exact)} instruments patches name the commit {commit[:9]}: '
                           + ', '.join(p.name for _, p in exact))
    if exact:
        pin, p = exact[0]
        return p, f'pin {pin}: {p.name}'
    if git and pins:
        tree = git('rev-parse', '--verify', '-q', f'{commit}^{{tree}}')
        if tree:
            same = [(pin, p) for pin, p in pins if git('rev-parse', '--verify', '-q', f'{pin}^{{tree}}') == tree]
            if len(same) > 1:
                raise IaPatchError(f'{len(same)} instruments patches are for pins with the tree of {commit[:9]}: '
                                   + ', '.join(p.name for _, p in same))
            if same:
                pin, p = same[0]
                return p, f'same tree as pin {pin}: {p.name}'
    d = Path(ia_dir) if ia_dir else IA_DIR
    return None, f'no ia-<pin>.patch in {d} for {commit[:9]}'


def by_base(commit: str, git, rows) -> tuple:
    """(Path, how) of the IA_PATCHES row whose base is the newest the commit contains (issue 0310), else (None, why)."""
    def contains(base, c):
        return git('merge-base', '--is-ancestor', base, c) is not None
    inside = [c for c in rows if contains(c['base'], commit)]
    newest = [c for c in inside if all(o is c or contains(o['base'], c['base']) for o in inside)]
    if not newest:
        bases = ', '.join(f"{c['base_name']} ({c['base'][:9]})" for c in rows)
        return None, f'the i0 commit {commit[:9]} contains none of the instruments patches\' bases ({bases})'
    c = newest[-1]
    if not Path(c['patch']).is_file():
        return None, f"the instruments patch {c['patch']} (base {c['base_name']}) is missing"
    return Path(c['patch']), f"by base: {c['base_name']} ({c['base'][:9]}), {c['name']}'s patch"


def pick(commit: str, git, rows, ia_dir: Path | None = None) -> tuple:
    """(Path, how) for the -ia build of `commit` with no --ia-patch: its pin's patch, else by base; (None, why)."""
    p, how = by_pin(commit, git, ia_dir)
    if p:
        return p, how
    p, how2 = by_base(commit, git, rows)
    if p:
        return p, how2
    return None, f'{how2}; and {how}'


# ---- what a patch touches, and its hunks ---------------------------------------------------------------------------

_ESC = {'a': '\a', 'b': '\b', 't': '\t', 'n': '\n', 'v': '\v', 'f': '\f', 'r': '\r', '"': '"', '\\': '\\'}


def _unquote(s: str) -> str:
    """A path as git writes it in a patch: "a/..." with C escapes (octal bytes for non-ASCII), or plain."""
    if not (len(s) >= 2 and s[0] == '"' and s[-1] == '"'):
        return s
    s = s[1:-1]
    out = bytearray()
    i = 0
    while i < len(s):
        ch = s[i]
        if ch == '\\' and i + 1 < len(s):
            nx = s[i + 1]
            if nx in '01234567':
                j = i + 1
                while j < len(s) and j < i + 4 and s[j] in '01234567':
                    j += 1
                out.append(int(s[i + 1:j], 8))
                i = j
                continue
            out += _ESC.get(nx, nx).encode('utf-8')
            i += 2
            continue
        out += ch.encode('utf-8')
        i += 1
    return out.decode('utf-8', 'replace')


def _header_path(rest: str, side: str) -> str | None:
    """The path of a '--- ' / '+++ ' line's rest; None for /dev/null."""
    rest = rest.rstrip('\r\n')
    if rest.startswith('"'):
        end = rest.find('"', 1)
        while end > 0 and rest[end - 1] == '\\':
            end = rest.find('"', end + 1)
        p = _unquote(rest[:end + 1]) if end > 0 else rest
    else:
        p = rest.split('\t', 1)[0]
    if p == '/dev/null':
        return None
    return p[2:] if p.startswith(side + '/') else p


def parse(data: bytes) -> dict:
    """{'old': [paths the patch reads at the commit], 'hunks': {new path: [@@ line, ...]}} of a git diff."""
    old, hunks = [], {}
    cur_old = cur_new = None
    for raw in data.decode('utf-8', 'replace').split('\n'):
        ln = raw.rstrip('\r')
        if ln.startswith('diff --git '):
            cur_old = cur_new = None
        elif ln.startswith('--- '):
            cur_old = _header_path(ln[4:], 'a')
            if cur_old and cur_old not in old:
                old.append(cur_old)
        elif ln.startswith('+++ '):
            cur_new = _header_path(ln[4:], 'b') or cur_old
            hunks.setdefault(cur_new or '', [])
        elif ln.startswith(('rename from ', 'copy from ')):
            p = _unquote(ln.split(' from ', 1)[1])
            if p not in old:
                old.append(p)
        elif ln.startswith('@@ ') and (cur_new or cur_old):
            hunks.setdefault(cur_new or cur_old, []).append(ln)
    return {'old': old, 'hunks': hunks}


# ---- the check -------------------------------------------------------------------------------------------------------

@dataclass
class CheckResult:
    commit: str
    patch: Path
    ok: bool
    files: int = 0
    seconds: float = 0.0
    rejected: list = field(default_factory=list)   # ['<file> hunk #<n> <@@ line>', ...]
    errors: list = field(default_factory=list)     # git apply's error lines

    def line(self) -> str:
        head = f'{self.patch.name} on {self.commit[:9]}'
        if self.ok:
            return f'OK {head} ({self.files} files, {self.seconds:.1f} s)'
        what = '; '.join(self.rejected) if self.rejected else '; '.join(self.errors[:6]) or 'git apply failed'
        return f'FAIL {head}: does not apply: {what}'

    def summary(self) -> str:
        """One line for a STOP: the failing hunks named."""
        if self.ok:
            return self.line()
        n = len(self.rejected)
        hunks = (f'{n} hunk{"s" if n != 1 else ""} rejected: ' + '; '.join(self.rejected)) if n else \
            '; '.join(self.errors[:6])
        return f'the instruments patch {self.patch.name} does not apply to {self.commit[:9]} ({hunks})'


_REJ_FILE = re.compile(r'^Applying patch (.+?) with (\d+) rejects?\.\.\.$')
_REJ_HUNK = re.compile(r'^Rejected hunk #(\d+)\.$')


def _rejected(stderr: str, hunks: dict) -> list:
    out, cur = [], None
    for ln in stderr.splitlines():
        m = _REJ_FILE.match(ln.strip())
        if m:
            cur = _unquote(m.group(1))
            continue
        m = _REJ_HUNK.match(ln.strip())
        if m and cur is not None:
            n = int(m.group(1))
            hs = hunks.get(cur) or []
            out.append(f'{cur} hunk #{n} {hs[n - 1]}' if 0 < n <= len(hs) else f'{cur} hunk #{n}')
    return out


def check(fork, commit: str, patch, scratch=None, git_cmd=('git',)) -> CheckResult:
    """git apply --check of `patch` on a git archive of the files it touches at `commit` in the clone `fork`. On a
    failure the same tree gets `git apply --reject` (a throw-away copy) to name every rejected hunk. IaPatchError when
    git cannot read the commit."""
    t0 = time.monotonic()
    patch = Path(patch).resolve()
    data = patch.read_bytes()
    info = parse(data)
    env = dict(os.environ, GIT_LITERAL_PATHSPECS='1')
    git = list(git_cmd)

    def run(args, **kw):
        return subprocess.run(git + list(args), capture_output=True, env=kw.pop('env', env), **kw)

    r = run(['-C', str(fork), 'rev-parse', '--verify', '-q', f'{commit}^{{commit}}'])
    if r.returncode != 0:
        raise IaPatchError(f'the fork clone {fork} has no commit {commit}')
    full = r.stdout.decode().strip()
    present = []
    if info['old']:
        r = run(['-C', str(fork), 'ls-tree', '-r', '-z', '--name-only', full, '--'] + info['old'])
        if r.returncode != 0:
            raise IaPatchError(f'git ls-tree {full[:9]} failed: {r.stderr.decode("utf-8", "replace").strip()}')
        present = [p for p in r.stdout.decode('utf-8', 'replace').split('\0') if p]
    if scratch:
        Path(scratch).mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ia-check-', dir=str(scratch) if scratch else None) as td:
        tree = Path(td) / 'tree'
        tree.mkdir()
        if present:
            r = run(['-C', str(fork), 'archive', '--format=tar', full, '--'] + present)
            if r.returncode != 0:
                raise IaPatchError(f'git archive {full[:9]} failed: {r.stderr.decode("utf-8", "replace").strip()}')
            with tarfile.open(fileobj=io.BytesIO(r.stdout)) as t:
                try:
                    t.extractall(tree, filter='data')
                except TypeError:   # Python without extraction filters
                    t.extractall(tree)
        # the tree is no repository: keep git from finding one above the scratch folder
        aenv = dict(env, GIT_CEILING_DIRECTORIES=str(Path(td)))
        r = run(['apply', '--check', '--whitespace=nowarn', str(patch)], cwd=tree, env=aenv)
        res = CheckResult(full, patch, r.returncode == 0, files=len(info['old']))
        if not res.ok:
            res.errors = [ln for ln in r.stderr.decode('utf-8', 'replace').splitlines() if ln.strip()]
            r2 = run(['apply', '--reject', '--verbose', '--whitespace=nowarn', str(patch)], cwd=tree, env=aenv)
            res.rejected = _rejected(r2.stderr.decode('utf-8', 'replace'), info['hunks'])
    res.seconds = time.monotonic() - t0
    return res


# ---- the command line ------------------------------------------------------------------------------------------------

def _lock_commit(deps: Path) -> str:
    t = (deps / 'i0.lock').read_text(encoding='utf-8')
    m = re.search(r'(?m)^commit\s*=\s*([0-9a-f]{40})\s*$', t)
    if not m:
        raise IaPatchError(f'{deps / "i0.lock"}: no commit line')
    return m.group(1)


def _rows():
    sys.path.insert(0, str(HERE))
    from stages import build   # noqa: E402  (the by-base rows; stages/build.py imports this module)
    return build.IA_PATCHES


def main(argv=None, out=print) -> int:
    ap = argparse.ArgumentParser(prog='iapatch.py', description=__doc__.split('\n\n')[0])
    ap.add_argument('--fork', type=Path, required=True, help='a clone of the DLL fork that has the commits')
    ap.add_argument('--commit', action='append', default=[], help='an i0 commit to check (repeatable); default: '
                                                                  'deps/i0.lock\'s commit and every pin file\'s pin')
    ap.add_argument('--patch', type=Path, help='check this file (as --ia-patch FILE) instead of the one the take picks')
    ap.add_argument('--ia-dir', type=Path, default=IA_DIR, help=f'the pin patches (default {IA_DIR})')
    ap.add_argument('--deps', type=Path, default=REPO / 'deps', help='the folder of i0.lock (default deps/)')
    ap.add_argument('--scratch', type=Path, help='where the throw-away trees go (default: the system temp folder)')
    try:
        a = ap.parse_args(argv)
    except SystemExit as e:
        return EXIT_ARGS if e.code not in (0, None) else EXIT_OK
    git = git_in(a.fork)
    if git('rev-parse', '--git-dir') is None:
        out(f'iapatch: error: --fork {a.fork}: not a git clone')
        return EXIT_ARGS
    if a.patch and not a.patch.is_file():
        out(f'iapatch: error: --patch {a.patch}: no such file')
        return EXIT_ARGS
    todo = []   # (commit, patch or None, label)
    try:
        if a.commit:
            for c in a.commit:
                if not COMMIT_RE.match(c.lower()):
                    out(f'iapatch: error: --commit {c!r}: 7-40 hex digits')
                    return EXIT_ARGS
                todo.append((c.lower(), a.patch, '--commit', 'given (--patch)'))
        else:
            todo.append((_lock_commit(a.deps), a.patch, 'deps/i0.lock', 'given (--patch)'))
            if not a.patch:
                todo += [(pin, p, 'pin file', 'on its own pin') for pin, p in pin_patches(a.ia_dir)]
        failed = 0
        for commit, patch, label, how in todo:
            full = git('rev-parse', '--verify', '-q', f'{commit}^{{commit}}')
            if not full:
                out(f'FAIL {label} {commit[:9]}: the fork clone {a.fork} has no such commit')
                failed += 1
                continue
            if not patch:
                patch, how = pick(full, git, _rows(), a.ia_dir)
                if not patch:
                    out(f'FAIL {label} {full[:9]}: no instruments patch: {how}')
                    failed += 1
                    continue
            res = check(a.fork, full, patch, a.scratch)
            out(f'{res.line()} [{label}; {how}]')
            failed += 0 if res.ok else 1
    except (IaPatchError, OSError) as e:
        out(f'iapatch: error: {e}')
        return EXIT_ARGS
    out(f'iapatch: {len(todo) - failed} of {len(todo)} apply')
    return EXIT_OK if not failed else EXIT_FAIL


if __name__ == '__main__':
    sys.exit(main())
