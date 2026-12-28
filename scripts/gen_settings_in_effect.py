#!/usr/bin/env python3
"""Generate src/core/config/SettingsInEffectGenerated.inc: for each setting the member that holds it after the load.

    python scripts/gen_settings_in_effect.py            write the file
    python scripts/gen_settings_in_effect.py --check    exit 1 when the file differs from what the sources give now
    python scripts/gen_settings_in_effect.py --left     print the reads that were not followed, with their function

At its start the program prints every setting whose value in effect is not the one the file asks for
(include/config/SettingsInEffect.hpp).  It cannot read its own source, so this script follows the loader's statements

    member = jval<T>(json, "section.setting", "old_short_name", default);      and
    member = section.value("setting", default);

from the setting to the member.  A local reference (``auto& rf = network_config_->ring_fix``) is resolved inside its
function.  Followed are only statements that store the value as it was read: a value that is parsed into another type, or
converted, or read into a local first, has no member to compare with.  Those settings are left out, and ``--left`` names
them.  A password, an account name, the path of a credentials file or an address (a login can stand in it) never enters
the table: its values go into a log.

A setting's other names stand beside it, separated by blanks: the old short name, the path under the section's old name,
and an earlier name whose value goes into the same member.

``python scripts/ledger_render.py`` runs it too, and ``ledger_render.py --check`` fails when the file is stale.
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
OUT = ROOT + "/src/core/config/SettingsInEffectGenerated.inc"
SOURCES = ("GnssConfigLoad.cpp", "GnssConfigLoadNetwork.cpp")

_FUNCTION = re.compile(r"^(?:    )?(?:static |inline )?[\w:<>&*, ]+?\b(?:GnssConfig::)?(\w+)\([^;{}]*\)\s*(?:const\s*)?\{", re.M)
_REFERENCE = re.compile(r"\b(?:auto|[\w:]+)\s*&\s*(\w+)\s*=\s*(\*?)((?:\w+(?:\.|->))*\w+(?:\(\))?)\s*;")
_SECTION = re.compile(r"&\s*(\w+)\s*=\s*(?:detail::)?jsection\(\s*json\s*,\s*\"([^\"]+)\"(?:\s*,\s*\"([^\"]*)\")?")
_SUBSECTION = re.compile(r"&\s*(\w+)\s*=\s*(\w+)\[\"(\w+)\"\]\s*;")
_STORE = re.compile(r"(?<![\w.>])((?:\w+(?:\.|->))*\w+)\s*=\s*(?:(?:detail::)?jval<[^;()]*?>|(\w+)\.value)\s*\(")
_LITERAL = re.compile(r"(?:true|false|-?\d[\d.]*(?:[eE][-+]?\d+)?|std::string\{\}|(?:std::string\()?\"[^\"\\]*\"\)?)")
_SECRET = re.compile(r"password|passwd|secret|token|_user$|username|login|credential|netrc"
                     r"|(?:^|[._])(?:auth|host|url)$", re.I)
_KEYWORDS = {"if", "for", "while", "switch", "catch", "return"}


def without_comments(text):
    """The text with every // comment blanked; a // inside a string literal stays."""
    return re.sub(r"\"(?:[^\"\\\n]|\\.)*\"|//[^\n]*", lambda m: m[0] if m[0][0] == '"' else "", text)


def arguments(text, at):
    """The arguments of the call whose opening bracket stands at @p at - 1, and the place behind its closing one."""
    depth, start, out, i, quoted = 0, at, [], at, False
    while True:
        c = text[i]
        if quoted:
            i += c == "\\"
            quoted = c != '"'
        elif c == '"':
            quoted = True
        elif c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                out.append(text[start:i].strip())
                return out, i + 1
            depth -= 1
        elif c == "," and depth == 0:
            out.append(text[start:i].strip())
            start = i + 1
        i += 1


def default_text(argument):
    """A default that is a plain literal, as JSON text; otherwise nothing."""
    if not _LITERAL.fullmatch(argument):
        return ""
    if argument == "std::string{}":
        return '""'
    if '"' in argument:
        return argument[argument.index('"'):argument.rindex('"') + 1]
    return argument if argument in ("true", "false") else json.dumps(float(argument))


def follow():
    """(rows, left): rows of (setting, other names, member, default text); left of (function, statement's start)."""
    rows, left = {}, []
    for name in SOURCES:
        with open(ROOT + "/src/core/config/" + name, encoding="utf-8", newline="") as fh:
            text = without_comments(fh.read().replace("\r\n", "\n"))
        starts = [(m.start(), m[1]) for m in _FUNCTION.finditer(text) if m[1] not in _KEYWORDS]
        for k, (begin, function) in enumerate(starts):
            body = text[begin:starts[k + 1][0] if k + 1 < len(starts) else len(text)]
            references = {var: (star, to) for var, star, to in _REFERENCE.findall(body)}
            sections = {"json": [""]}   # a section's path, then its old one
            if function.startswith("loadNetwork"):
                sections["nw"] = ["network"]
            for var, path, old in _SECTION.findall(body):
                sections[var] = [path] + ([old] if old not in ("", path) else [])
            for _ in range(3):
                for var, parent, child in _SUBSECTION.findall(body):
                    if parent in sections:
                        sections[var] = [(p + "." + child).lstrip(".") for p in sections[parent]]
            for m in _STORE.finditer(body):
                args, end = arguments(body, m.end())
                if m[2]:   # section.value("setting", default)
                    if m[2] not in sections or len(args) != 2 or not args[0].startswith('"'):
                        left.append((function, body[m.start():end]))
                        continue
                    key, default = args[0].strip('"'), args[1]
                    setting, *others = [(p + "." + key).lstrip(".") for p in sections[m[2]]]
                elif len(args) >= 4 and args[0] == "json" and re.fullmatch(r"\"[\w.]+\"", args[1]):
                    setting, others, default = args[1].strip('"'), [args[2].strip('"')], args[3]
                else:
                    left.append((function, body[m.start():end]))
                    continue
                if _SECRET.search(setting):
                    left.append((function, setting + " (never printed)"))
                    continue
                member, seen = m[1], set()
                while True:
                    head = re.match(r"\w+", member)[0]
                    if head not in references or head in seen:
                        break
                    seen.add(head)
                    star, to = references[head]
                    rest = member[len(head):]
                    member = to + ("->" + rest[1:] if star and rest.startswith(".") else rest)
                declared = re.search(r"[\w>&]\s+$", body[:m.start()]) and not body[:m.start()].rstrip().endswith("else")
                if declared or not re.match(r"\w+_\b", member) or not body[end:].lstrip().startswith(";"):
                    left.append((function, setting))
                    continue
                # A setting read twice into the same member is one row; into two members, it has no single value.
                row = ([o for o in others if o], member, default_text(default))
                if setting in rows and rows[setting] is not None and rows[setting][1] != member:
                    rows[setting] = None
                    left.append((function, setting + " (two members)"))
                elif setting not in rows:
                    rows[setting] = row
    # Two settings of one member, one after the other in the loader: the loader reads the first when the file has it, and the
    # second is its earlier name.
    first = {}
    for setting, row in list(rows.items()):
        if row is None:
            continue
        if row[1] in first:
            first[row[1]][1][0].extend([setting] + row[0])
            rows[setting] = None
            left.append(("", "%s (another name of %s)" % (setting, first[row[1]][0])))
        else:
            first[row[1]] = (setting, row)
    return [(s, " ".join(r[0])) + r[1:] for s, r in sorted(rows.items()) if r is not None], left


def render():
    rows, _ = follow()
    out = ["// GENERATED by scripts/gen_settings_in_effect.py from the loader (%s)." % ", ".join(SOURCES),
           "// Do not edit: run the script again after a setting is added to the loader or its member changes.",
           "//",
           "// Included by src/core/config/SettingsInEffect.cpp only, inside GnssConfig::settingsInEffect().",
           "// The setting, its other names, the member that holds it, its default as JSON (empty: not a literal).", ""]
    for setting, others, member, default in rows:
        out.append("add(%s, %s, %s, %s);" % (json.dumps(setting), json.dumps(others), member, json.dumps(default)))
    return "\n".join(out) + "\n"


def main(argv):
    if argv == ["--left"]:
        for function, what in follow()[1]:
            print("%-44s %s" % (function, " ".join(what.split())[:120]))
        return 0
    text = render()
    if argv == ["--check"]:
        try:
            with open(OUT, encoding="utf-8", newline="") as fh:
                same = fh.read().replace("\r\n", "\n") == text
        except OSError:
            same = False
        print("the table of settings in effect is %s" % ("up to date" if same else
                                                          "STALE: run scripts/gen_settings_in_effect.py"))
        return 0 if same else 1
    if argv:
        print(__doc__)
        return 2
    with open(OUT, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)
    print("wrote %s (%d settings)" % (os.path.relpath(OUT, ROOT), text.count("\nadd(")))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
