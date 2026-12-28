#!/usr/bin/env python3
"""Static check of gnss_core's unity batches (GNSS_UNITY): which sources would collide in their batch.

CMake joins gnss_core's sources, in their CMakeLists.txt order, into batches of GNSS_UNITY_BATCH_SIZE, leaving out the
sources of GNSS_UNITY_EXCLUDE and those with a COMPILE_FLAGS property.  Two sources of one batch collide when both
declare, in the same named namespace, a name with internal linkage: a function or variable in an unnamed namespace or
declared static, a namespace-scope const or constexpr variable (internal in C++17), a type or alias in an unnamed
namespace.  A source that includes windows.h (directly, or through curl/curl.h or winsock2.h) is reported too: its
macros reach the sources after it.  The check reads the sources and CMakeLists.txt only, and takes seconds.  With
--cache FILE what it found in each source is kept in FILE, and the next run reads only the sources changed since.

    python scripts/unity_scan.py                 check the batches as CMakeLists.txt makes them; exit 1 on a collision
    python scripts/unity_scan.py --suggest       also the sources to add to GNSS_UNITY_EXCLUDE until none is left
    python scripts/unity_scan.py --root <worktree> [--batch N]
    python scripts/unity_scan.py --cmake         only the sources to leave out beyond GNSS_UNITY_EXCLUDE, separated by
                                                 semicolons (a CMake list; empty when there is none), exit 0

CMakeLists.txt runs it with --cmake when it configures a unity tree and compiles the sources it names on their own, so
a collision the scan sees does not stop a -Unity build (scripts/wt_build.ps1 -Unity).  It is a scan, not a compiler: it
does not see a collision through a macro defined in a header, an overload that only becomes ambiguous through a
`using namespace` leak (reported, not judged), or a source that relies on a batch neighbour for an include it does not
have itself (the plain build's job: scripts/wt_build.ps1 -Plain).
"""
import argparse
import functools
import os
import pickle
import re
import sys

KW = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'decltype', 'static_assert', 'alignof', 'catch', 'operator',
      'template', 'typename', 'noexcept', 'requires'}
LEAKY = re.compile(r'^[ \t]*#[ \t]*include\s*<(windows|winsock2|ws2tcpip|curl/curl)\.h>', re.M)

_before, _now = {}, {}     # (function, path, arguments): ((size, time stamp), result), of the last run and of this one


def per_file(f):
    """A function of one file's text: its result is taken from the last run (load) while size and time stamp of the file
    are the same, the rule by which Ninja judges a file too."""
    @functools.wraps(f)
    def g(path, *args):
        key = (f.__name__, path, *args)
        if key not in _now:
            st = os.stat(path)
            mark, last = (st.st_size, st.st_mtime_ns), _before.get(key)
            _now[key] = last if last and last[0] == mark else (mark, f(path, *args))
        return _now[key][1]
    return g


def _version():
    """What a kept result depends on besides its file: Python and these scripts."""
    here = os.path.dirname(os.path.abspath(__file__))
    return sys.version, *(open(os.path.join(here, s), encoding='utf-8').read() for s in ('unity_scan.py', 'unity_tests.py'))


def load(cache):
    """The results of the last run, unless the file is missing, damaged or of other scripts: then every file is read."""
    try:
        with open(cache, 'rb') as f:
            version, kept = pickle.load(f)
        if version == _version():
            _before.update(kept)
    except Exception:
        pass


def save(cache):
    """Written beside and renamed, so a run that is stopped leaves the last file whole.  Without it the next run is slower, no more."""
    try:
        with open(cache + '.new', 'wb') as f:
            pickle.dump((_version(), _now), f)
        os.replace(cache + '.new', cache)
    except OSError as e:
        print(f'the results of this scan are not kept: {e}', file=sys.stderr)


def cmake_lists(root):
    """gnss_core's sources in order, GNSS_UNITY_EXCLUDE, the COMPILE_FLAGS sources and the default batch size."""
    text = open(os.path.join(root, 'CMakeLists.txt'), encoding='utf-8').read()
    lines = text.split('\n')
    start = next(i for i, l in enumerate(lines) if re.match(r'\s*add_library\(gnss_core\s+STATIC', l))
    sources = []
    for l in lines[start:]:
        code = re.sub(r'#.*', '', l)
        if l is lines[start]:
            code = code.split('STATIC', 1)[1]
        sources += [t for t in re.findall(r'"([^"]+)"|(\S+\.(?:cpp|c))', code) for t in t if t]
        if re.search(r'\)\s*$', re.sub(r'"[^"]*"', '', code)):
            break
    sources = [s.strip('"') for s in sources if s.endswith(('.cpp', '.c'))]
    block = text.split('# BEGIN unity exclusions')[1].split('# END unity exclusions')[0] if '# BEGIN unity exclusions' in text else ''
    exclude = {l.strip() for l in block.split('\n') if l.strip() and not l.strip().startswith('#')}
    flagged = set()
    for m in re.finditer(r'set_source_files_properties\((.*?)PROPERTIES\s+COMPILE_FLAGS', text, re.S):
        flagged |= {t for t in re.sub(r'#[^\n]*', '', m.group(1)).split() if t.endswith(('.cpp', '.c'))}
    mb = re.search(r'set\(GNSS_UNITY_BATCH_SIZE\s+(\d+)', text)
    return sources, exclude, flagged, int(mb.group(1)) if mb else 16


@functools.lru_cache(maxsize=None)
def read(path):
    return open(path, encoding='utf-8', errors='replace').read()


def strip(text):
    text = re.sub(r'//[^\n]*', '', text)
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    text = re.sub(r'R"(\w*)\((.*?)\)\1"', '""', text, flags=re.S)
    text = re.sub(r'"(?:\\.|[^"\\\n])*"', '""', text)
    return re.sub(r"'(?:\\.|[^'\\\n])'", "''", text)


@per_file
def declarations(path, every=False):
    """(kind, name, named-namespace scope) of the names a source declares that its batch neighbours see: those with
    internal linkage, or with `every` the types, aliases and functions of its named namespaces as well."""
    raw = read(path)
    macros = set(re.findall(r'^[ \t]*#[ \t]*define\s+(\w+)', raw, re.M)) - set(re.findall(r'^[ \t]*#[ \t]*undef\s+(\w+)', raw, re.M))
    macros = {m for m in macros if not m.endswith(('_HPP', '_H', '_HPP_', '_H_'))}
    text = re.sub(r'^[ \t]*#[^\n]*(?:\\\n[^\n]*)*', '', strip(raw), flags=re.M)
    found, stack, start, inside = [], [], 0, 0     # inside: the open braces that are no namespace's
    for m in re.finditer('[{};]', text):
        i, c = m.start(), m.group()
        if inside:
            inside += (c == '{') - (c == '}')
            start = i + 1
            continue
        anon = any(s[0] == 'anon' for s in stack)
        scope = '::'.join(s[1] for s in stack if s[0] == 'ns')
        piece = text[start:i].strip()
        if c == '{':
            mns = re.search(r'\bnamespace\s*([\w:]*)\s*$', piece)
            if mns:
                stack.append(('ns', mns.group(1)) if mns.group(1) else ('anon',))
            else:
                if piece:
                    h = re.sub(r'^.*;', '', piece).strip()
                    mt = re.match(r'(?:template\s*<.*>\s*)?(?:struct|class|union|enum(?:\s+class)?)\s+(\w+)', h, re.S)
                    if mt and (anon or every):
                        found.append(('type', mt.group(1), scope))
                    elif not mt and (h.endswith((')', 'const', 'noexcept', 'override')) or re.search(r'\)\s*->\s*[\w:<>, ]+$', h)):
                        mf = re.search(r'([A-Za-z_]\w*)\s*\((?:[^()]|\([^()]*\))*\)\s*(?:const)?\s*(?:noexcept)?\s*(?:->.*)?$', h, re.S)
                        if mf and mf.group(1) not in KW and '::' not in h[:mf.start(1)][-2:]:
                            if anon or every or re.match(r'(?:template\s*<.*?>\s*)?(?:inline\s+)?static\b', h, re.S):
                                found.append(('function', mf.group(1), scope))
                    elif '(' not in h and (anon or re.search(r'\b(static|constexpr|const)\b', h)):
                        mv = re.search(r'[\w>*&]\s+([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*=?\s*$', h)      # X a = {..}; X a{..};
                        if mv:
                            found.append(('variable', mv.group(1), scope))
                inside = 1
        elif c == '}':
            if stack:
                stack.pop()
        elif piece:
            mu = re.match(r'using\s+namespace\s+([\w:]+)$', piece)
            ma = re.match(r'(?:template\s*<.*>\s*)?using\s+(\w+)\s*=', piece, re.S)
            head = piece.split('=')[0]
            if mu:
                found.append(('using-namespace', mu.group(1), scope))
            elif ma and (anon or every):
                found.append(('alias', ma.group(1), scope))
            elif not piece.startswith(('using', 'typedef', 'extern', 'friend', 'template', 'namespace')):
                internal = anon or re.match(r'(?:inline\s+)?static\b', piece) or (
                    re.search(r'\b(constexpr|const)\b', head) and not re.search(r'\b(extern|inline)\b', piece))
                if internal and '(' not in head:
                    mv = re.search(r'([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*(?:\{.*)?$', head.strip())
                    if mv and mv.group(1) not in KW:
                        found.append(('variable', mv.group(1), scope))
        start = i + 1
    return found + [('macro', m, '') for m in sorted(macros)], bool(LEAKY.search(raw))


def batches(sources, out, size):
    pool = [s for s in sources if s not in out]
    return [pool[k:k + size] for k in range(0, len(pool), size)]


def collisions(batch_list, decl):
    hits = []
    for bi, b in enumerate(batch_list):
        seen = {}
        for s in b:
            for kind, name, scope in decl[s][0]:
                if kind == 'using-namespace':
                    continue
                key = ('#', name) if kind == 'macro' else (scope, name)
                if key in seen and seen[key] != s:
                    hits.append((bi, s, kind, (scope + '::' if scope else '') + name, seen[key]))
                else:
                    seen.setdefault(key, s)
    return hits


def leave_out(sources, out, size, decl, leaky):
    """The sources to compile on their own, besides `out`, until no batch holds a collision: every source that
    includes windows.h, then the later source of the first colliding pair, the batches formed again after each."""
    extra = list(leaky)
    while True:
        h = collisions(batches(sources, out | set(extra), size), decl)
        if not h:
            return extra
        extra.append(h[0][1])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('--batch', type=int)
    ap.add_argument('--suggest', action='store_true')
    ap.add_argument('--cmake', action='store_true')
    ap.add_argument('--cache')
    a = ap.parse_args()
    if a.cache:
        load(a.cache)
    sources, exclude, flagged, size = cmake_lists(a.root)
    flagged &= set(sources)
    size = a.batch or size
    decl = {s: declarations(os.path.join(a.root, s)) for s in sources if s not in flagged}
    if a.cache:
        save(a.cache)
    out = exclude | flagged
    blist = batches(sources, out, size)
    hits = collisions(blist, decl)
    leaky = [s for b in blist for s in b if decl[s][1]]
    if a.cmake:
        print(';'.join(leave_out(sources, out, size, decl, leaky)))
        return 0
    leaks = [(s, n) for b in blist for s in b for k, n, _ in decl[s][0] if k == 'using-namespace']
    print(f'gnss_core: {len(sources)} sources, {len(exclude)} in GNSS_UNITY_EXCLUDE, {len(flagged)} with COMPILE_FLAGS, '
          f'{len(blist)} batches of {size}')
    for bi, s, kind, name, first in hits:
        print(f'  COLLISION batch {bi}: {kind} {name} in {s} and {first}')
    for s in leaky:
        print(f'  WINDOWS HEADER in a batch: {s} (its macros reach the sources after it)')
    if leaks:
        print(f'  note: {len(leaks)} source(s) with a file-scope `using namespace` that reaches the sources after them in '
              f'their batch (no collision by itself): ' + ', '.join(sorted({f"{os.path.basename(s)} ({n})" for s, n in leaks})))
    if a.suggest and (hits or leaky):
        print('add to GNSS_UNITY_EXCLUDE (the later source of each pair; the batches shift after each):')
        for s in leave_out(sources, out, size, decl, leaky):
            print(f'    {s}')
    if not hits and not leaky:
        print('  no collision')
    return 1 if hits or leaky else 0


if __name__ == '__main__':
    sys.exit(main())
