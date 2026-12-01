"""A/B of the CvGameDatabase replacement against the closed library, plus our x86 vs x64 check (issues 1402, 1403;
clean-room harness of ticket 0931, D332).

    python run_ab.py --out DIR [--work DIR] [--config debug|release] [--skip-build] [--src FORK] [--unlocked]
                     [--sqlite-zip PATH] [--closed-dll PATH] [--db PATH] [--only dbquery|probes]

Steps (all output under --out and --work, nothing written anywhere else; the closed DLL's folder and the database
master are only read):
 1. build_db.py --arch x86 and --arch x64 into DIR/lib-x86, DIR/lib-x64;
 2. copy the closed CvGameDatabaseWin32Final Release.dll (SHA-256 checked) and the lua51_Win32.dll it imports from
    the game folder of the release descriptor (never a game install) into DIR/run-closed;
 3. export names (exports-compare.txt): our x86 DLL must export every name of the closed import library
    CvGameDatabaseWin32.lib (fork) except the out-of-scope classes (BinaryIO, ResultsCache, XMLSerializer,
    Database::Scripting::Lua) and no name that library does not have; our x64 DLL must export exactly
    ab/vectors/exports-x64.txt; neither may export a sqlite3_* name;
 4. compile ab/dbquery.cpp and ab/probes.cpp once per architecture and link each three times: x86 + closed import
    library, x86 + our CvGameDatabase_x86.lib, x64 + our CvGameDatabase_x64.lib;
 5. dbquery: run each on a fresh copy of the gameplay database (SHA-256 checked) and compare the outputs: closed x86
    vs ours x86 (the A/B) and ours x86 vs ours x64. Lines starting with '~' (the memory-statistics report) are
    compared by their figures only: how many there are and the last one (the prepared-statement count). Every other
    difference must match an entry of EXPLAINED below;
 6. probes: run every probe (probes --list) in its own process with an empty scratch folder, for each of the three
    builds, and compare output and exit code the same way. A probe on which the closed library crashes is listed in
    REFERENCE_CRASHES: ours must not crash there, and its output is checked against
    ab/vectors/probes-candidate/<probe>.txt (the behaviour the clean-room specification requires instead).
Put --work (database copies, probe scratch databases) on an internal drive: on a USB drive every commit waits for the
disk and the probes take hours. Default: --out.
Exit status 0 when every comparison has no unexplained difference; 1 otherwise; 2 on a setup error.
"""
import argparse
import difflib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
DBDIR = HERE.parent
sys.path.insert(0, str(DBDIR))
import build_db  # noqa: E402

sys.path.insert(0, str(HERE.parents[3] / 'tools' / 'release'))
import descriptor  # noqa: E402

# Issue 3502 (epic 3500): the closed library's game folder and the gameplay database come from the release descriptor
# (tools/release/releases/<tag>.json; the current one, or $C5_RELEASE).
# Ticket 0856 (after fork issue #6): the exported tree has no tools/release/releases/. Then, and only then (no releases
# folder and no $C5_RELEASE), one warning line: --closed-dll and --db have no default, and the database's SHA-256 (a
# descriptor value) is not checked. The closed DLL's SHA-256 is still checked.
REL = descriptor.load_if_present('run_ab', '--closed-dll and --db have no default and the database SHA-256 is not '
                                           'checked')
CLOSED_DIR = REL.game_dir if REL else None
CLOSED_DLL_NAME = 'CvGameDatabaseWin32Final Release.dll'
CLOSED_DLL_SHA = 'f95637398ce10012c785b0dc952686db82613f702a8511bbc7ac822896949563'
CLOSED_DEPS = ['lua51_Win32.dll']  # MSVCR90/MSVCP90 come from the system's WinSxS (the DLL's manifest)
DB_MASTER = REL.test_db if REL else None
DB_SHA = REL.test_db_sha256 if REL else None
OUT_OF_SCOPE = re.compile(r'BinaryIO|ResultsCache|XMLSerializer|@Lua@Scripting')
VECTORS = HERE / 'vectors'
EXPORTS_X64 = VECTORS / 'exports-x64.txt'
PROBES_CANDIDATE = VECTORS / 'probes-candidate'
PROGRAMS = ('dbquery', 'probes')

# Differences that are understood (regex over one diff line, '-' = first run, '+' = second run), per comparison.
# Each entry: (comparison, regex, explanation); README.md "Differences from the closed library" names each one.
EXPLAINED = [
    ('closed-vs-ours-x86', r'^[-+]  LOG0 "In Query - select \* from NoSuchTable where ID = 0(\.0)? "$',
     'SelectAt(R, table, column, double): the closed library writes the value 0.0 as "0", ours as "0.0" '
     '(difference D1); same rows'),
    ('closed-vs-ours-x86', r'^[-+]  LOG0\[0\] "In Query - select \* from NoSuch where a = 0(\.0)? (LIMIT 1)?"$',
     'SelectAt(R, table, column, double), probes selectat_double_0 and _0_single: the closed library writes 0.0 as '
     '"0" and drops the LIMIT clause, ours writes "0.0" and keeps it (D1)'),
]

# Probes on which the closed library crashes (README.md names the behaviour ours has instead).
REFERENCE_CRASHES = {
    'selectat_double_2': 'D1: a double other than 0.0',
    'selectat_double_2_single': 'D1',
    'selectat_double_1_5': 'D1',
    'selectat_double_minus3': 'D1',
    'unopened_memstats': 'D2: CalculateMemoryStats on a connection that is not open',
    'unopened_statementcount': 'D3: StatementCount on a connection that is not open',
    'unopened_statementsql': 'D3: StatementSQL on a connection that is not open',
    'unopened_busytimeout': 'D3: SetBusyTimeout on a connection that is not open',
    'select_long_error': 'D5: a logged message built from a long SQL text',
}

CFG = {}  # run settings (the database path, the work folder)


def sha256(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def run(cmd, env=None, cwd=None, timeout=None):
    r = subprocess.run(cmd, env=env, cwd=cwd, capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout + r.stderr).strip()


def build_libs(a, out, log):
    for arch in ('x86', 'x64'):
        cmd = [sys.executable, str(DBDIR / 'build_db.py'), '--out', str(out / f'lib-{arch}'), '--arch', arch,
               '--config', a.config, '--src', str(a.src)] + (['--unlocked'] if a.unlocked else [])
        if a.sqlite_zip:
            cmd += ['--sqlite-zip', str(a.sqlite_zip)]
        rc, text = run(cmd)
        log(f'build_db {arch}: exit {rc}')
        if rc != 0:
            log(text)
            sys.exit(2)


def export_names(path, mode):
    if mode == 'exports':
        rc, text = run([str(build_db.LLVM_BIN / 'llvm-readobj.exe'), '--coff-exports', str(path)])
        return sorted({ln.split('Name: ', 1)[1].strip() for ln in text.splitlines() if 'Name: ' in ln})
    rc, text = run([str(build_db.LLVM_BIN / 'llvm-nm.exe'), '--defined-only', str(path)])
    names = set()
    for ln in text.splitlines():
        parts = ln.split()
        if len(parts) >= 3 and parts[2].startswith('__imp_'):
            names.add(parts[2][len('__imp_'):])
    return sorted(names)


def compare_exports(a, out, log):
    closed_lib = a.src / 'CvGameDatabase' / 'lib' / 'CvGameDatabaseWin32.lib'
    lib_names = export_names(closed_lib, 'implib')
    required = sorted(n for n in lib_names if not OUT_OF_SCOPE.search(n))
    ours = export_names(out / 'lib-x86' / 'CvGameDatabase_x86.dll', 'exports')
    ours64 = export_names(out / 'lib-x64' / 'CvGameDatabase_x64.dll', 'exports')
    want64 = [ln.strip() for ln in EXPORTS_X64.read_text().splitlines() if ln.strip() and not ln.startswith('#')]
    missing = sorted(set(required) - set(ours))
    # A name of the closed library outside the scope may be exported (XmlSerializer.h defines
    # XMLSerializer::ErrorMessage inline with CvGameDatabaseAPI, so every library that includes it exports it).
    extra = sorted(set(ours) - set(lib_names))
    missing64 = sorted(set(want64) - set(ours64))
    extra64 = sorted(set(ours64) - set(want64))
    sqlite_names = sorted(n for n in set(ours) | set(ours64) if n.startswith('sqlite3'))
    lines = [f'closed import library {closed_lib}: {len(lib_names)} names, {len(required)} in scope',
             f'ours x86: {len(ours)} exports; missing {len(missing)}, extra {len(extra)}',
             f'ours x64: {len(ours64)} exports; expected {len(want64)}; missing {len(missing64)}, extra {len(extra64)}',
             f'sqlite3_* exports: {len(sqlite_names)}']
    lines += ['  missing x86 ' + n for n in missing] + ['  extra x86 ' + n for n in extra]
    lines += ['  missing x64 ' + n for n in missing64] + ['  extra x64 ' + n for n in extra64]
    lines += ['  sqlite ' + n for n in sqlite_names]
    (out / 'exports-compare.txt').write_text('\n'.join(lines) + '\n')
    for ln in lines[:4 + 40]:
        log(ln)
    return not (missing or extra or missing64 or extra64 or sqlite_names)


def build_programs(a, out, log):
    exes = {}
    closed_lib = a.src / 'CvGameDatabase' / 'lib' / 'CvGameDatabaseWin32.lib'
    for arch in ('x86', 'x64'):
        env = build_db.vcvars_env(arch)
        links = [('ours', out / 'lib-x64' / 'CvGameDatabase_x64.lib', out / 'lib-x64' / 'CvGameDatabase_x64.dll')]
        if arch == 'x86':
            links = [('closed', closed_lib, out / 'run-closed' / CLOSED_DLL_NAME),
                     ('ours', out / 'lib-x86' / 'CvGameDatabase_x86.lib', out / 'lib-x86' / 'CvGameDatabase_x86.dll')]
        for prog in PROGRAMS:
            obj = out / f'{prog}-{arch}.obj'
            args = build_db.base_args(arch, a.config) + ['/std:c++14', '/W4', '/WX']
            args += [f'/D{d}' for d in build_db.PREDEFS[a.config]]
            args += [f'/imsvc{a.src / d}' for d in build_db.INCLUDE_DIRS]
            rc, text = run([str(build_db.CLANG_CL)] + args + [str(HERE / f'{prog}.cpp'), f'/Fo{obj}'], env=env)
            if text:
                log(text)
            if rc != 0:
                sys.exit(2)
            for who, lib, dll in links:
                rundir = out / ('run-closed' if who == 'closed' else f'run-ours-{arch}')
                rundir.mkdir(parents=True, exist_ok=True)
                if who == 'ours':
                    shutil.copy2(dll, rundir / dll.name)
                exe = rundir / f'{prog}.exe'
                rc, text = run([str(build_db.LLD_LINK), '/nologo', f'/machine:{arch}', f'/out:{exe}', '/DEBUG',
                                f'/pdb:{exe.with_suffix(".pdb")}', str(obj), str(lib)], env=env)
                if rc != 0:
                    log(text)
                    sys.exit(2)
                exes[f'{prog}:{who}-{arch}'] = exe
                log(f'linked {exe} against {lib.name}')
    return exes


def rmtree(p):
    if p.exists():
        shutil.rmtree(p, onerror=lambda f, q, e: (os.chmod(q, 0o666), f(q)))


def run_dbquery(name, exe, log):
    work = CFG['work'] / f'work-{name}'
    rmtree(work)
    (work / 'scratch').mkdir(parents=True)
    db = work / 'gameplay.db'
    shutil.copyfile(CFG['db'], db)  # not copy2: the master is read-only and the copy must be writable
    result = work / 'dbquery.txt'
    t0 = time.time()
    rc, text = run([str(exe), str(db), str(work / 'scratch'), str(result)], cwd=str(exe.parent), timeout=1800)
    log(f'dbquery {name}: exit {rc} in {time.time() - t0:.1f} s; '
        f'{result.stat().st_size if result.exists() else 0} bytes; sha256 {sha256(result) if result.exists() else "-"}')
    if text:
        log(text[:2000])
    if rc != 0 or not result.exists():
        sys.exit(2)
    return result


def diff_lines(la, lb, na, nb):
    return [d for d in difflib.unified_diff(la, lb, na, nb, n=0, lineterm='')
            if not d.startswith(('---', '+++', '@@'))]


def classify(label, diff):
    unexplained, explained = [], {}
    for d in diff:
        for comp, rx, why in EXPLAINED:
            if comp == label and re.search(rx, d):
                explained[why] = explained.get(why, 0) + 1
                break
        else:
            unexplained.append(d)
    return unexplained, explained


def figures(lines):
    """The memory-statistics report is compared by its figures, not its text: per '~' line, the number of figures
    (runs of digits) in the quoted report and the last one (the prepared-statement count)."""
    out = []
    for ln in lines:
        nums = re.findall(r'\d+', ln.split('"', 1)[1] if '"' in ln else '')
        out.append((len(nums), nums[-1] if nums else None))
    return out


def compare_dbquery(label, a_path, b_path, out, log):
    la = a_path.read_text(encoding='latin-1').splitlines()
    lb = b_path.read_text(encoding='latin-1').splitlines()
    tilde_a = [ln for ln in la if ln.startswith('~')]
    tilde_b = [ln for ln in lb if ln.startswith('~')]
    ma = [ln for ln in la if not ln.startswith('~')]
    mb = [ln for ln in lb if not ln.startswith('~')]
    diff = diff_lines(ma, mb, a_path.parent.name, b_path.parent.name)
    unexplained, explained = classify(label, diff)
    if figures(tilde_a) != figures(tilde_b):
        unexplained.append(f'~ memory statistics: figures (count, statements) differ: {figures(tilde_a)} vs '
                           f'{figures(tilde_b)}')
    (out / f'diff-dbquery-{label}.txt').write_text('\n'.join(diff) + '\n')
    summary = {'comparison': label, 'lines_a': len(la), 'lines_b': len(lb),
               'tables': sum(1 for ln in ma if ln.startswith('TABLE ')),
               'dump_rows': sum(1 for ln in ma if ln.startswith('  R')),
               'cells': sum(ln.count('\t') for ln in ma if ln.startswith('  R')),
               'diff_lines': len(diff), 'explained': explained, 'unexplained': len(unexplained),
               'tilde_lines_a': len(tilde_a), 'tilde_lines_b': len(tilde_b)}
    log(f'dbquery {label}: {json.dumps(summary)}')
    for d in unexplained[:40]:
        log(f'  UNEXPLAINED {d[:300]}')
    return summary


def run_probes(exes, log):
    rc, text = run([str(exes['probes:ours-x64']), '--list'])
    names = [ln.strip() for ln in text.splitlines() if ln.strip()]
    results = {}
    for who in ('closed-x86', 'ours-x86', 'ours-x64'):
        exe = exes[f'probes:{who}']
        pdir = CFG['work'] / f'probes-{who}'
        rmtree(pdir)
        pdir.mkdir(parents=True)
        for n in names:
            scratch = pdir / f'{n}.scratch'
            scratch.mkdir()
            res = pdir / f'{n}.txt'
            try:
                r = subprocess.run([str(exe), str(scratch), str(res), n], cwd=str(exe.parent), capture_output=True,
                                   text=True, timeout=120)
                code = r.returncode & 0xFFFFFFFF
            except subprocess.TimeoutExpired:
                code = 'timeout'
            body = res.read_text(encoding='latin-1') if res.exists() else ''
            results[(who, n)] = (code, body)
            (pdir / f'{n}.exit').write_text(f'{code if isinstance(code, str) else hex(code)}\n')
    log(f'probes: {len(names)} probes x 3 builds')
    return names, results


def compare_probes(names, results, out, log):
    unexplained_all = []
    explained_all = {}
    report = []
    for n in names:
        c_code, c_body = results[('closed-x86', n)]
        a_code, a_body = results[('ours-x86', n)]
        b_code, b_body = results[('ours-x64', n)]
        if n in REFERENCE_CRASHES:
            want_file = PROBES_CANDIDATE / f'{n}.txt'
            if c_code == 0:
                unexplained_all.append(f'{n}: listed as a closed-library crash but the closed library exited 0')
            if a_code != 0:
                unexplained_all.append(f'{n}: ours x86 exit {a_code} (must not crash: {REFERENCE_CRASHES[n]})')
            if want_file.exists():
                want = [ln for ln in want_file.read_text(encoding='latin-1').splitlines() if not ln.startswith('#')]
                d = diff_lines(want, a_body.splitlines(), 'expected', 'ours-x86')
                unexplained_all += [f'{n}: {x}' for x in d]
            report.append(f'{n}: closed exit {c_code}, ours exit {a_code} (closed-library crash: '
                          f'{REFERENCE_CRASHES[n]})')
        else:
            if c_code != a_code:
                unexplained_all.append(f'{n}: exit code closed {c_code} ours {a_code}')
            d = diff_lines(c_body.splitlines(), a_body.splitlines(), 'closed-x86', 'ours-x86')
            u, e = classify('closed-vs-ours-x86', d)
            unexplained_all += [f'{n}: {x}' for x in u]
            for k, v in e.items():
                explained_all[k] = explained_all.get(k, 0) + v
            report.append(f'{n}: exit {c_code}/{a_code}, {len(d)} differing lines, {len(u)} unexplained')
        if a_code != b_code:
            unexplained_all.append(f'{n}: exit code ours x86 {a_code} x64 {b_code}')
        d64 = diff_lines(a_body.splitlines(), b_body.splitlines(), 'ours-x86', 'ours-x64')
        unexplained_all += [f'{n} (x86 vs x64): {x}' for x in d64]
    (out / 'probes-compare.txt').write_text('\n'.join(report + [''] + ['UNEXPLAINED ' + u for u in unexplained_all])
                                            + '\n')
    log(f'probes: {len(names)} compared, explained {json.dumps(explained_all)}, unexplained {len(unexplained_all)}')
    for u in unexplained_all[:60]:
        log(f'  UNEXPLAINED {u[:300]}')
    return {'probes': len(names), 'explained': explained_all, 'unexplained': len(unexplained_all)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--work', type=Path, default=None,
                    help='folder for the database copies and the probes\' scratch databases (default: --out); put it '
                         'on a fixed internal drive')
    ap.add_argument('--config', choices=['debug', 'release'], default='release')
    ap.add_argument('--src', type=Path, default=None,
                    help='DLL fork source, checked against deps/dll.lock (build.py resolve_src); default '
                         f'{build_db.DEFAULT_SRC} if it is at the locked commit')
    ap.add_argument('--unlocked', action='store_true', help='allow a git --src at another commit')
    ap.add_argument('--sqlite-zip', type=Path)
    ap.add_argument('--closed-dll', type=Path, default=CLOSED_DIR / CLOSED_DLL_NAME if CLOSED_DIR else None,
                    help=f'the closed {CLOSED_DLL_NAME} (default: in the game_dir of the release descriptor; required '
                         'without a descriptor)')
    ap.add_argument('--db', type=Path, default=DB_MASTER,
                    help='the gameplay database (default: the test_db of the release descriptor; required without one)')
    ap.add_argument('--skip-build', action='store_true', help='reuse DIR/lib-x86 and DIR/lib-x64')
    ap.add_argument('--only', choices=list(PROGRAMS), help='run only the dbquery comparison or only the probes')
    a = ap.parse_args()
    for flag, v in (('--closed-dll', a.closed_dll), ('--db', a.db)):
        if v is None:
            ap.error(f'{flag} is required: there is no release descriptor to take it from')
    try:
        a.src = build_db.x64build.resolve_src(a.src, a.unlocked)['src']
    except build_db.x64build.SrcError as e:
        sys.exit(f'run_ab: FAILED: {e}')
    CFG['db'] = a.db
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    CFG['work'] = (a.work or a.out).resolve()
    CFG['work'].mkdir(parents=True, exist_ok=True)
    logf = open(out / 'run_ab.log', 'w', encoding='utf-8')

    def log(t=''):
        print(t, flush=True)
        logf.write(t + '\n')
        logf.flush()

    log(f'run_ab: out={out} work={CFG["work"]} config={a.config} src={a.src}')
    if DB_SHA is None:  # ticket 0856: no descriptor, so no expected hash
        log(f'database {CFG["db"]} sha256 {sha256(CFG["db"])} (not checked: no release descriptor)')
    elif sha256(CFG['db']) != DB_SHA:
        log(f'error: {CFG["db"]}: sha256 is not {DB_SHA}')
        sys.exit(2)
    else:
        log(f'database {CFG["db"]} sha256 {DB_SHA}')
    if sha256(a.closed_dll) != CLOSED_DLL_SHA:
        log(f'error: {a.closed_dll}: sha256 is not {CLOSED_DLL_SHA}')
        sys.exit(2)
    rc_dir = out / 'run-closed'
    rc_dir.mkdir(exist_ok=True)
    shutil.copy2(a.closed_dll, rc_dir / CLOSED_DLL_NAME)
    for d in CLOSED_DEPS:
        shutil.copy2(a.closed_dll.parent / d, rc_dir / d)
    log(f'closed DLL {CLOSED_DLL_NAME} sha256 {CLOSED_DLL_SHA} (+ {", ".join(CLOSED_DEPS)}) copied to {rc_dir}')

    if not a.skip_build:
        build_libs(a, out, log)
    for arch in ('x86', 'x64'):
        dll = out / f'lib-{arch}' / f'CvGameDatabase_{arch}.dll'
        log(f'ours {dll.name} sha256 {sha256(dll)}')
    names_ok = compare_exports(a, out, log)
    exes = build_programs(a, out, log)
    summary = {'export_names_ok': names_ok}
    ok = names_ok
    if a.only in (None, 'dbquery'):
        res = {k: run_dbquery(k, exes[f'dbquery:{k}'], log) for k in ('closed-x86', 'ours-x86', 'ours-x64')}
        s1 = compare_dbquery('closed-vs-ours-x86', res['closed-x86'], res['ours-x86'], out, log)
        s2 = compare_dbquery('ours-x86-vs-x64', res['ours-x86'], res['ours-x64'], out, log)
        summary.update(dbquery_ab=s1, dbquery_x86_vs_x64=s2,
                       outputs={k: {'sha256': sha256(v), 'bytes': v.stat().st_size} for k, v in res.items()})
        ok = ok and s1['unexplained'] == 0 and s2['unexplained'] == 0
    if a.only in (None, 'probes'):
        names, results = run_probes(exes, log)
        s3 = compare_probes(names, results, out, log)
        summary.update(probes=s3)
        ok = ok and s3['unexplained'] == 0
    (out / 'summary.json').write_text(json.dumps(summary, indent=1))
    log('RESULT: ' + ('PASS' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
