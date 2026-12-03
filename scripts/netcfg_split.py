r"""Card BLD step 3, proposal 1: move the network section of the configuration into its own header.

Re-applicable on any tip that still has the layout of 2026-12-02 (it refuses, and says why, when it does not):

  1. include/config/GnssConfigTypes.hpp: the top-level declarations from the one that defines ClosedLoopConfig
     through the one that defines NetworkConfig, and the one that defines NetworkConsumerConfig, move verbatim (with
     their comments) to a new header include/config/NetworkConfigTypes.hpp, which includes GnssConfigTypes.hpp.
  2. include/config/GnssConfig.hpp: the member `NetworkConfig network_config_` becomes a NetworkConfigHolder (a
     deep-copying holder declared in that header); the moved types it names are declared, not defined; each inline
     member function whose body reads the network section keeps its declaration (and its Doxygen) and moves its body
     to src/core/config/NetworkConfigTypes.cpp, with the holder's members.
  3. src/core/config/*.cpp: `network_config_.` becomes `network_config_->`, any other use `(*network_config_)`.
  4. Every header, source and test that reads the section (getNetworkConfig() followed by a member, the holder, or
     a moved type's name outside comments) includes config/NetworkConfigTypes.hpp, next to its configuration
     include.
  5. CMakeLists.txt: src/core/config/NetworkConfigTypes.cpp after src/core/config/GnssConfig.cpp.

Usage: python netcfg_split.py <worktree> [--dry-run]
Prints what it moved and changed; with --dry-run it writes nothing.
"""
import os
import re
import sys

WT = sys.argv[1]
DRY = '--dry-run' in sys.argv
TYPES = os.path.join(WT, 'include', 'config', 'GnssConfigTypes.hpp')
CFG = os.path.join(WT, 'include', 'config', 'GnssConfig.hpp')
NEW_H = os.path.join(WT, 'include', 'config', 'NetworkConfigTypes.hpp')
NEW_CPP = os.path.join(WT, 'src', 'core', 'config', 'NetworkConfigTypes.cpp')
CMAKE = os.path.join(WT, 'CMakeLists.txt')
INCLUDE_LINE = '#include "config/NetworkConfigTypes.hpp"'
FIRST, LAST, ALSO = 'ClosedLoopConfig', 'NetworkConfig', []
writes = {}


def fail(msg):
    sys.exit('netcfg_split: refused: ' + msg)


def read(p):
    return writes.get(p) if p in writes else open(p, encoding='utf-8', errors='surrogateescape', newline='').read()


def write(p, text):
    writes[p] = text


_MASK = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def _blank(m):
    s = m.group(0)
    if s[0] in '"\'':
        return s[0] + ' ' * (len(s) - 2) + s[-1]
    return re.sub(r'[^\n]', ' ', s)


def mask(text):
    """The text with comments, strings and character literals blanked (same length), for brace counting."""
    return _MASK.sub(_blank, text)


def top_level_chunks(text, ns_open):
    """Split the body of the namespace that opens at ns_open (index of its '{') into chunks, each ending at a ';' or
    '}' that returns to namespace depth; a chunk owns the comments and blank lines before it."""
    m = mask(text)
    depth, i, start, chunks = 0, ns_open + 1, ns_open + 1, []
    while i < len(m):
        c = m[i]
        if c == '{':
            depth += 1
        elif c == '}':
            if depth == 0:
                return chunks, i  # closing brace of the namespace
            depth -= 1
            if depth == 0:
                j = i + 1
                while j < len(m) and m[j] in ' \t':
                    j += 1
                if j < len(m) and m[j] == ';':
                    i = j
                end = text.find('\n', i)
                end = len(text) if end < 0 else end + 1
                chunks.append((start, end))
                start, i = end, end
                continue
        elif c == ';' and depth == 0:
            end = text.find('\n', i)
            end = len(text) if end < 0 else end + 1
            chunks.append((start, end))
            start, i = end, end
            continue
        i += 1
    fail('unbalanced namespace in ' + TYPES)


def defines(chunk_text):
    m = re.search(r'^\s*(?:struct|class|enum\s+class|enum)\s+(\w+)\s*(?::\s*[\w:]+\s*)?\{', mask(chunk_text), re.M)
    return m.group(1) if m else None


# ---------------------------------------------------------------- 1. the types header
types_text = read(TYPES)
mns = re.search(r'^namespace\s+GnssProcessor\s*\{', types_text, re.M)
if not mns:
    fail('no "namespace GnssProcessor {" in GnssConfigTypes.hpp')
chunks, ns_close = top_level_chunks(types_text, mns.end() - 1)
names = [defines(types_text[a:b]) for a, b in chunks]
if FIRST not in names or LAST not in names:
    fail(f'{FIRST} or {LAST} is not a top-level type of GnssConfigTypes.hpp')
k0, k1 = names.index(FIRST), names.index(LAST)
# a type that GnssConfig itself names (a member held by value, an initializer, an accessor of its own) stays in
# GnssConfigTypes.hpp, so GnssConfig.hpp needs no more than `struct NetworkConfig;`
cfg_masked = mask(read(CFG))
keep = {n for n in names[k0:k1 + 1] if n and n != LAST and re.search(r'\b' + n + r'\b', cfg_masked)}
take = [k for k in range(k0, k1 + 1) if names[k] not in keep] + [names.index(a) for a in ALSO if a in names]
moved = [names[k] for k in take if names[k]]
moved_text = ''.join(types_text[chunks[k][0]:chunks[k][1]] for k in take)
kept_text = types_text
for k in sorted(take, reverse=True):
    a, b = chunks[k]
    kept_text = kept_text[:a] + kept_text[b:]
# a declaration left in GnssConfigTypes.hpp must not name a moved type
kept_masked = mask(kept_text)
for n in moved:
    if re.search(r'\b' + n + r'\b', kept_masked):
        fail(f'GnssConfigTypes.hpp still names {n} after the cut')
pre = types_text[:mns.start()]
std_includes = ''.join(l + '\n' for l in pre.splitlines() if l.startswith('#include <'))
new_header = ('#pragma once\n'
              '/**\n'
              ' * @file NetworkConfigTypes.hpp\n'
              ' * @brief The network section of the configuration (the `network.*` keys): its structs and enums.\n'
              ' *\n'
              ' * Held apart from config/GnssConfigTypes.hpp so that a new network key recompiles the sources that read\n'
              ' * the network section and no other. GnssConfig holds the section behind NetworkConfigHolder and returns\n'
              ' * it from GnssConfig::getNetworkConfig(); a source that reads a member includes this header.\n'
              ' */\n'
              '#include "config/GnssConfigTypes.hpp"\n'
              + std_includes +
              '\nnamespace GnssProcessor {\n'
              + moved_text +
              '\n}  // namespace GnssProcessor\n')
write(NEW_H, new_header)
write(TYPES, kept_text)

# ---------------------------------------------------------------- 2. GnssConfig.hpp
cfg = read(CFG)
mmember = re.search(r'^(\s*)NetworkConfig(\s+)network_config_\s*;', cfg, re.M)
if not mmember:
    fail('no "NetworkConfig network_config_;" member in GnssConfig.hpp')
cfg = cfg[:mmember.start()] + mmember.group(1) + 'NetworkConfigHolder network_config_;' + cfg[mmember.end():]
mclass = re.search(r'^\s*class\s+GnssConfig\b[^;{]*\{', cfg, re.M)
if not mclass:
    fail('no class GnssConfig in GnssConfig.hpp')
cm_ = mask(cfg)
# inline member functions (at the class's own depth) whose body reads the section
moved_fns = []
pos = mclass.end()
depth, i, last_end = 0, pos, pos
fn_re = re.compile(r'\)\s*(?:const)?\s*(?:noexcept)?\s*(?:override)?\s*$')
while i < len(cm_):
    c = cm_[i]
    if c in ';}' and depth == 0:
        if c == '}':
            break
        last_end = i + 1
    elif c == '{':
        if depth == 0:
            head_start = last_end
            d, j = 1, i + 1
            while d:
                d += {'{': 1, '}': -1}.get(cm_[j], 0)
                j += 1
            body_m = cm_[i:j]
            head_m = cm_[head_start:i]
            # skip access specifiers at the start of the head
            acc = re.match(r'(\s*(?:public|private|protected)\s*:)*', head_m)
            sig_from = head_start + (acc.end() if acc else 0)
            whole = re.fullmatch(r'\{\s*return\s+network_config_\s*;\s*\}', body_m)  # the section itself: stays inline
            if not whole and re.search(r'\bnetwork_config_\b|getNetworkConfig\(\)\s*\.', body_m) and fn_re.search(head_m):
                moved_fns.append((sig_from, i, j))
            last_end = j
            i = j
            continue
        depth += 1
    elif c == '}':
        depth -= 1
    i += 1
defs = []
for head_start, b0, b1 in sorted(moved_fns, reverse=True):
    head = cfg[head_start:b0]
    body = cfg[b0:b1]
    hm = mask(head)
    lead = len(hm) - len(hm.lstrip())
    sig = head[lead:].rstrip()
    # the Doxygen and the indentation before the signature stay; the declaration replaces the definition
    decl = head[:lead] + sig + ';'
    msig = re.match(r'(.*?)\b(\w+)\s*\((.*)\)\s*((?:const)?\s*(?:noexcept)?)\s*$', mask(sig).replace('\n', ' '), re.S)
    if not msig:
        fail('cannot read the signature: ' + sig[:120])
    ret, name = sig[:msig.start(2)].strip(), msig.group(2)
    ret = re.sub(r'\b(inline|virtual|static)\b\s*', '', ret).strip()
    rest = sig[msig.start(2) + len(name):].strip()
    body2 = re.sub(r'\bnetwork_config_\s*\.', 'network_config_->', body).replace('\r\n', '\n').strip()
    inner = re.sub(r'^\s*\n', '', body2[1:-1])
    if '\n' in inner or len(inner) > 80:
        import textwrap
        body2 = '{\n' + textwrap.indent(textwrap.dedent(inner.rstrip()), '    ') + '\n}'
    defs.append(f'{ret} GnssConfig::{name}{rest} {body2}\n')
    cfg = cfg[:head_start] + decl + cfg[b1:]
defs.reverse()
# declarations of the moved types GnssConfig.hpp still names
named = [n for n in moved if re.search(r'\b' + n + r'\b', mask(cfg))]
fwd = []
for n in named:
    kind = re.search(r'^\s*(struct|class|enum\s+class|enum)\s+' + n + r'\b(\s*:\s*[\w:]+)?', mask(new_header), re.M)
    if kind.group(1) == 'enum' and not kind.group(2):
        fail(f'{n} is a plain enum without a fixed type and cannot be declared ahead')
    fwd.append(f'    {re.sub(r"\s+", " ", kind.group(1))} {n}{kind.group(2) or ""};')
holder = ('''
    /**
     * @brief The network section of the configuration, held behind a declared type.
     *
     * GnssConfig.hpp declares NetworkConfig and does not define it (config/NetworkConfigTypes.hpp does), so a new
     * network key recompiles only the sources that read the section. Copies are deep; a moved-from holder is not
     * used (moves copy).
     */
    class NetworkConfigHolder {
    public:
        NetworkConfigHolder();                                        ///< a default-constructed section
        ~NetworkConfigHolder();
        NetworkConfigHolder(const NetworkConfigHolder& other);        ///< deep copy
        NetworkConfigHolder& operator=(const NetworkConfigHolder& other);  ///< deep copy
        NetworkConfig& operator*() { return *p_; }                    ///< the section
        const NetworkConfig& operator*() const { return *p_; }        ///< the section
        NetworkConfig* operator->() { return p_.get(); }              ///< a member of the section
        const NetworkConfig* operator->() const { return p_.get(); }  ///< a member of the section
    private:
        std::unique_ptr<NetworkConfig> p_;
    };
''')
decl_block = ('\n    // The network section\'s types are defined in config/NetworkConfigTypes.hpp.\n'
              + '\n'.join(fwd) + '\n' + holder)
mns2 = re.search(r'^namespace\s+GnssProcessor\s*\{\s*\n', cfg, re.M)
if not mns2 or mns2.start() > mclass.start():
    fail('no namespace GnssProcessor ahead of class GnssConfig')
# place the declarations just before the class's Doxygen block
cls_start = mclass.start()
doc = cfg.rfind('/**', 0, cls_start)
insert_at = doc if doc > mns2.end() and cfg[doc:cls_start].count('*/') == 1 else cls_start
insert_at = cfg.rfind('\n', 0, insert_at) + 1
cfg = cfg[:insert_at] + decl_block + '\n' + cfg[insert_at:]
cfg = re.sub(r'(\{\s*return\s+)network_config_(\s*;\s*\})', r'\1*network_config_\2', cfg)
if '#include <memory>' not in cfg:
    fail('GnssConfig.hpp does not include <memory>')
write(CFG, cfg)

# ---------------------------------------------------------------- the new source
new_cpp = ('/**\n'
           ' * @file NetworkConfigTypes.cpp\n'
           ' * @brief NetworkConfigHolder, and the GnssConfig accessors that read the network section.\n'
           ' */\n'
           '#include "config/GnssConfig.hpp"\n'
           + INCLUDE_LINE + '\n'
           '\nnamespace GnssProcessor {\n\n'
           'NetworkConfigHolder::NetworkConfigHolder() : p_(std::make_unique<NetworkConfig>()) {}\n'
           'NetworkConfigHolder::~NetworkConfigHolder() = default;\n'
           'NetworkConfigHolder::NetworkConfigHolder(const NetworkConfigHolder& other)\n'
           '    : p_(std::make_unique<NetworkConfig>(*other.p_)) {}\n'
           'NetworkConfigHolder& NetworkConfigHolder::operator=(const NetworkConfigHolder& other) {\n'
           '    if (this != &other) *p_ = *other.p_;\n'
           '    return *this;\n'
           '}\n\n'
           + '\n'.join(defs) +
           '\n}  // namespace GnssProcessor\n')
write(NEW_CPP, new_cpp)

# ---------------------------------------------------------------- 3. the loader
for f in sorted(os.listdir(os.path.join(WT, 'src', 'core', 'config'))):
    p = os.path.join(WT, 'src', 'core', 'config', f)
    if not f.endswith('.cpp') or p == NEW_CPP:
        continue
    t = read(p)
    t2 = re.sub(r'\bnetwork_config_\s*\.', 'network_config_->', t)
    t2 = re.sub(r'(?<![\w>*(])\bnetwork_config_\b(?!\s*->)', '(*network_config_)', t2)
    if t2 != t:
        write(p, t2)

# ---------------------------------------------------------------- 4. the includes
pat = re.compile(r'\bgetNetworkConfig\s*\(|\bnetwork_config_\b|\b(' + '|'.join(moved) + r')\b')
need, incs = [], []
for top in ('include', 'src', 'tests'):
    for root, _, fs in os.walk(os.path.join(WT, top)):
        for f in fs:
            p = os.path.join(root, f)
            if not f.endswith(('.hpp', '.h', '.cpp', '.inc')) or p in (NEW_H, NEW_CPP, CFG, TYPES):
                continue
            t = read(p)
            if INCLUDE_LINE in t or not pat.search(mask(t)):
                continue
            (incs if f.endswith('.inc') else need).append(p)
# a fragment (.inc) takes no include of its own: the files that include it take it
for inc in incs:
    base = os.path.basename(inc)
    for top in ('include', 'src', 'tests'):
        for root, _, fs in os.walk(os.path.join(WT, top)):
            for f in fs:
                p = os.path.join(root, f)
                if p not in need and f.endswith(('.hpp', '.h', '.cpp')) and re.search(
                        r'#\s*include\s*"[^"]*' + re.escape(base) + '"', read(p)):
                    need.append(p)
added = []
for p in need:
            t = read(p)
            lines = t.split('\n')
            idx = None
            for anchor in ('#include "config/GnssConfig.hpp"', '#include "config/GnssConfigTypes.hpp"'):
                idx = next((k for k, l in enumerate(lines) if l.strip().startswith(anchor)), None)
                if idx is not None:
                    break
            if idx is None:
                idx = max((k for k, l in enumerate(lines[:200]) if l.startswith('#include "')), default=None)
            if idx is None:
                fail('no include line to place the new include after in ' + os.path.relpath(p, WT))
            nl = '\r\n' if '\r\n' in t else '\n'
            lines.insert(idx + 1, INCLUDE_LINE + ('\r' if lines[idx].endswith('\r') else ''))
            write(p, '\n'.join(lines))
            added.append(os.path.relpath(p, WT).replace('\\', '/'))

# ---------------------------------------------------------------- 5. CMake
cmake = read(CMAKE)
anchor = re.search(r'^(\s*)src/core/config/GnssConfig\.cpp\s*$', cmake, re.M)
if not anchor:
    fail('no src/core/config/GnssConfig.cpp line in CMakeLists.txt')
cmake = cmake[:anchor.end()] + '\n' + anchor.group(1) + 'src/core/config/NetworkConfigTypes.cpp' + cmake[anchor.end():]
write(CMAKE, cmake)

# ---------------------------------------------------------------- 6. the tools that read the type header
gen = os.path.join(WT, 'tests', 'support', 'gen_config_dump.py')
g = read(gen)
a1 = 'TYPES_HPP = ROOT / "include" / "config" / "GnssConfigTypes.hpp"'
a2 = '    parse_file_scopes(TYPES_HPP.read_text(encoding="utf-8"))'
if a1 not in g or a2 not in g:
    fail('tests/support/gen_config_dump.py no longer reads TYPES_HPP as expected')
g = g.replace(a1, a1 + '\nNETWORK_TYPES_HPP = ROOT / "include" / "config" / "NetworkConfigTypes.hpp"  # the network section')
g = g.replace(a2, a2 + '\n    parse_file_scopes(NETWORK_TYPES_HPP.read_text(encoding="utf-8"))')
write(gen, g)
lk = os.path.join(WT, 'scripts', 'loader_keys.py')
k = read(lk)
b1 = 'CONFIG_HEADERS = [ROOT + "/include/config/GnssConfigTypes.hpp"]'
if b1 not in k:
    fail('scripts/loader_keys.py no longer names CONFIG_HEADERS as expected')
write(lk, k.replace(b1, 'CONFIG_HEADERS = [ROOT + "/include/config/GnssConfigTypes.hpp",\n'
                        '                  ROOT + "/include/config/NetworkConfigTypes.hpp"]'))

print(f'kept in GnssConfigTypes.hpp (named by GnssConfig itself): {sorted(keep)}')
print(f'moved {len(moved)} top-level declarations to config/NetworkConfigTypes.hpp '
      f'({moved_text.count(chr(10))} lines): {", ".join(moved)}')
print(f'GnssConfig.hpp: {len(defs)} accessor bodies moved to NetworkConfigTypes.cpp; '
      f'{len(fwd)} types declared ahead: {", ".join(named)}')
print(f'include added to {len(added)} files')
for a in added:
    print('  +', a)
if not DRY:
    for p, t in writes.items():
        open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(t)
    print(f'wrote {len(writes)} files')
else:
    print('dry run: nothing written')
