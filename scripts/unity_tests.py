#!/usr/bin/env python3
"""Batches of test files for gnss_tests (GNSS_UNITY_TESTS): which files may be compiled as one translation unit.

Test files repeat each other's helper names (networkConfig, kL1, Harness), so CMake's batches in listed order do not
compile.  This script chooses the batches instead, in listed order, up to --batch files each.  A file joins a batch when
  - no file of the batch declares, at namespace scope, a name the new file declares or mentions, or that stands at
    namespace scope in a header only the new file includes, nor the other way round: no file and no header meets a name
    of a neighbour (inside a class or a function a header's own names are found first);
  - all have the same file-scope `using namespace` lines, so that none reaches a file without it, and a name two of
    them bring in (`using X::name;`, `namespace name = X;`) comes from one place;
  - all reach the network run's state header, or none does: that header is most of such a file's compile time, and it is
    compiled once a batch.
A file that includes windows.h stays alone.  The check reads the sources and CMakeLists.txt only, and takes seconds.

    python scripts/unity_tests.py [--root <worktree>] [--batch N]     the batches, one a line
    python scripts/unity_tests.py --cmake                             the same as a CMake list: name|file|file;name|...
    ... --cache FILE                                                  keep what each file holds; the next run reads only
                                                                      the files changed since (unity_scan.py)

CMakeLists.txt runs it with --cmake when GNSS_UNITY_TESTS is on.  A batch is named after its first file, so a new test
file renames none.  It is a scan, not a compiler: a file that does not compile in its batch goes to ALONE.  A batch
hides an include that a file lacks, because the files after another see its headers too: a changed test file is also
compiled in the plain tree (scripts/wt_build.ps1 -Plain).
"""
import argparse
import functools
import os
import re
import sys

import unity_scan

STATE_HEADER = 'include/network/state/RunContext.hpp'
ALONE = {
    # declares its own GnssProcessor::(unnamed)::System: a header that comes after it in a batch finds two
    'tests/network/test_network_detached_fold.cpp',
}
# GoogleTest's macros look like functions to the scan
GTEST = {'TEST', 'TEST_F', 'TEST_P', 'TYPED_TEST', 'TYPED_TEST_P', 'TYPED_TEST_SUITE', 'TYPED_TEST_SUITE_P',
         'REGISTER_TYPED_TEST_SUITE_P', 'INSTANTIATE_TEST_SUITE_P', 'INSTANTIATE_TYPED_TEST_SUITE_P'}
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
OPEN = re.compile(r'\bnamespace\b[\w\s:]*$|\bextern\s*""\s*$|\benum\b(?!\s+(?:class|struct)\b)[^;]*$')
ENUM = re.compile(r'\benum\b(?!\s+(?:class|struct)\b)[^;{]*\{([^}]*)\}')


def test_files(root):
    """gnss_tests' sources under tests/, in the order of CMakeLists.txt."""
    text = re.sub(r'#[^\n]*', '', open(os.path.join(root, 'CMakeLists.txt'), encoding='utf-8').read())
    block = re.search(r'add_executable\(gnss_tests\s([^)]*)\)', text).group(1)
    return [s for s in block.replace('"', ' ').split() if s.startswith('tests/')]


@unity_scan.per_file
def names(path):
    """Of a test file: what it declares, its `using namespace` lines, the names it imports, all names it mentions."""
    code = unity_scan.strip(unity_scan.read(path))
    found, _ = unity_scan.declarations(path, True)
    declares = {name for kind, name, _ in found if kind != 'using-namespace'} - GTEST
    declares |= {e.split('=')[0].strip() for body in ENUM.findall(code) for e in body.split(',')} - {''}
    directives = frozenset((name, scope) for kind, name, scope in found if kind == 'using-namespace')
    imports = {n.rsplit('::', 1)[1]: n.lstrip(':') for n in re.findall(r'\busing\s+([\w:]*::\w+)\s*;', code)}
    imports |= {n: x.lstrip(':') for n, x in re.findall(r'\bnamespace\s+(\w+)\s*=\s*([\w:]+)\s*;', code)}
    return declares, directives, imports, {sys.intern(w) for w in re.findall(r'[A-Za-z_]\w*', code)}


class TestFile:
    def __init__(self, root, path):
        full = os.path.join(root, path)
        self.path = path
        self.alone = unity_scan.declarations(full, True)[1] or path in ALONE
        self.declares, self.directives, self.imports, self.mentions = names(full)
        self.headers = headers(root, path)
        self.network = STATE_HEADER in self.headers
        self.strange = set()     # the headers it does not include that have a name it declares

    def fits(self, batch):
        return all(self.network == o.network and self.directives == o.directives
                   and not self.declares & o.mentions and not o.declares & self.mentions
                   and not self.strange & o.headers and not o.strange & self.headers
                   and all(o.imports.get(name, x) == x for name, x in self.imports.items()) for o in batch)


@unity_scan.per_file
def surface(path):
    """The names a header has at namespace scope: outside every brace but those of namespaces and plain enums."""
    code = unity_scan.strip(unity_scan.read(path))
    text, level, start = [], [], 0
    for m in re.finditer('[{};]', code):
        piece, start = code[start:m.start()], m.end()
        outside = all(level)
        if outside:
            text.append(piece)
        if m.group() == '{':
            level.append(outside and OPEN.search(piece) is not None)
        elif m.group() == '}' and level:
            level.pop()
    return set(re.findall(r'[A-Za-z_]\w*', ' '.join(text)))


@unity_scan.per_file
def quoted(path):
    return INCLUDE.findall(unity_scan.read(path))


@functools.lru_cache(maxsize=None)
def includes(root, path):
    """The project's headers a file includes directly."""
    found = []
    for name in quoted(os.path.join(root, path)):
        for base in (os.path.dirname(path), 'include', 'tests'):
            q = os.path.normpath(os.path.join(base, name)).replace('\\', '/')
            if os.path.exists(os.path.join(root, q)):
                found.append(q)
                break
    return found


def headers(root, path):
    """All the project's headers a file includes, directly or through others."""
    seen, todo = set(), [path]
    while todo:
        for q in includes(root, todo.pop()):
            if q not in seen:
                seen.add(q)
                todo.append(q)
    return seen


def batches(root, size):
    files, result = [TestFile(root, p) for p in test_files(root)], []
    declared, where = set().union(*(f.declares for f in files)), {}
    for h in set().union(*(f.headers for f in files)):
        for name in declared & surface(os.path.join(root, h)):
            where.setdefault(name, set()).add(h)
    if not os.path.exists(os.path.join(root, STATE_HEADER)):
        print(f'unity_tests.py: no {STATE_HEADER}; the batches work, but are slower to compile', file=sys.stderr)
    for f in files:
        f.strange = set().union(*(where.get(name, set()) for name in f.declares)) - f.headers
    for f in files:
        batch = None if f.alone else next((b for b in result if len(b) < size and not b[0].alone and f.fits(b)), None)
        if batch is None:
            result.append([f])
        else:
            batch.append(f)
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('--batch', type=int, default=8)
    ap.add_argument('--cmake', action='store_true')
    ap.add_argument('--cache')
    a = ap.parse_args()
    if a.cache:
        unity_scan.load(a.cache)
    result = [[f.path for f in b] for b in batches(a.root, a.batch)]
    if a.cache:
        unity_scan.save(a.cache)
    named = [(re.sub(r'\W', '_', b[0][len('tests/'):-len('.cpp')]), b) for b in result]
    if a.cmake:
        print(';'.join('|'.join([name] + b) for name, b in named if len(b) > 1))
        return 0
    print(f'gnss_tests: {sum(map(len, result))} test files, {len(result)} compilations '
          f'({sum(len(b) == 1 for b in result)} files alone)')
    for name, b in named:
        print(f'  {name}: ' + ' '.join(b))
    return 0


if __name__ == '__main__':
    sys.exit(main())
