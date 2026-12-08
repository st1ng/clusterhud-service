#!/usr/bin/env python3
"""Check the family profiles against docs/FAMILIES.md.

Reads docs/FAMILIES.md and every src/profile/*.c, and reports each number in a
profile initialiser that does not appear in that family's section or in the
"Common to every family" and "Common to every MOST family" sections. Generic profiles are checked against
their bullet in "Generic profiles". Comments and string literals are ignored.

The colour tables (palette_day / palette_night) are checked against tools/hud_colours.py instead (the tables of
docs/HUD_COLOURS.md), entry by entry (transparent as CHS_COLOUR_TRANSPARENT, never measured as CHS_COLOUR_UNKNOWN, black 0); a family that HUD_COLOURS.md does not cover must have none. The
shared figures of src/profile/profile_internal.h (the GUIDANCE guess, the 1.5.2 tones) are checked against their sections.

Exit status: 0 when every number has a table row, 1 otherwise.

Allowed without a table row (named here, so each exception is visible):
  most_inst, most_tx = 0xFF   "not applicable" marker of backend.h
"""

import glob
import importlib.util
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAMILIES = os.path.join(ROOT, "docs", "FAMILIES.md")
PROFILE_GLOB = os.path.join(ROOT, "src", "profile", "*.c")

ALLOWED = {
    "most_inst": {0xFF},
    "most_tx": {0xFF},
}

INTERNAL = os.path.join(ROOT, "src", "profile", "profile_internal.h")
HUD_COLOURS = os.path.join(ROOT, "tools", "hud_colours.py")

COMMON = "Common to every MOST family"
COMMON_ALL = "Common to every family"
GENERIC = "Generic profiles"


def numbers(text):
    """Every integer in text, decimal or hex, as a set of values."""
    # tables write 120,... as thousands only when three digits follow the comma
    text = re.sub(r"(?<![(\d,])(\d{1,3}),(\d{3})(?!\d)", r"\1\2", text)
    values = set()
    hexnum = r"(?<![A-Za-z_\d])0[xX][0-9A-Fa-f]+"  # not the "0x" inside "640x160"
    for m in re.finditer(hexnum, text):
        values.add(int(m.group(), 16))
    rest = re.sub(hexnum, " ", text)
    rest = re.sub(r"(?<=\d)x(?=\d)", " ", rest)  # "1280x480"
    for m in re.finditer(r"(?<![A-Za-z_\d])-?\d+", rest):
        values.add(int(m.group()))
    return values


def read_sections(path):
    """Map section name to its text. Level-2 headings give the names."""
    sections = {}
    name = None
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("## "):
                title = line[3:].strip()
                if title.startswith(COMMON_ALL):
                    name = COMMON_ALL
                else:
                    name = COMMON if title.startswith(COMMON) else title.split(" ")[0]
                if title.startswith(GENERIC):
                    name = GENERIC
                sections[name] = ""
            elif name is not None:
                sections[name] += line
    return sections


def family_numbers(sections, family):
    """Numbers a family's profile may use: its section, its generic bullet, and the common sections."""
    values = set()
    own = sections.get(family, "")
    if not own:
        generic = sections.get(GENERIC, "")
        for line in generic.splitlines():
            if line.startswith("- `%s`" % family):
                own += line
    values |= numbers(own)
    values |= numbers(sections.get(COMMON, ""))
    values |= numbers(sections.get(COMMON_ALL, ""))
    return values, bool(own)


def strip_code(text):
    """Remove comments and string literals so only initialiser code is left."""
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r'"(?:[^"\\\n]|\\.)*"', '""', text)
    return text


# include/clusterhud.h: flags in the top byte of a palette entry
TRANSPARENT = 0x01000000  # CHS_COLOUR_TRANSPARENT
UNKNOWN = 0x02000000      # CHS_COLOUR_UNKNOWN


def colour_tables():
    """(family, display) -> {"day": [...], "night": [...]} as 0x00RRGGBB integers from tools/hud_colours.py; transparent
    (None there) is CHS_COLOUR_TRANSPARENT, a colour never measured (hud_colours.UNKNOWN) is CHS_COLOUR_UNKNOWN, black stays 0."""
    spec = importlib.util.spec_from_file_location("hud_colours", HUD_COLOURS)
    hc = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(hc)

    def ints(cols):
        return [TRANSPARENT if c is None else UNKNOWN if c == hc.UNKNOWN else int(c, 16) for c in cols]

    def both(t):
        return {"day": ints(t["day"]), "night": ints(t["night"])}

    return {
        # MINI F5x: the classic design (FR coding byte 0x55 bits 1..0 = 1); the HUD is the only display that draws
        ("mini-f5x-hud", "HUD"): both(hc.MINI_F5X["classic"]),
        # MINI digital: one map for both displays, day and night (the profile's HUD has no transport, so no table)
        ("mini-digital", "CLUSTER"): {"day": ints(hc.MINI_DIGITAL), "night": ints(hc.MINI_DIGITAL)},
        # BMW 6WB: table 0 (coding 0 / 3 / blank), the cluster's and the HUD's own
        ("bmw-6wb", "CLUSTER"): both(hc.BMW_6WB[0]),
        ("bmw-6wb", "HUD"): both(hc.BMW_6WB_HUD[0]),
    }


def palette_numbers(line):
    """The entries of a one-line palette initialiser, in order."""
    m = re.search(r"\{([^}]*)\}", line)
    if not m:
        return None
    names = {"CHS_COLOUR_TRANSPARENT": TRANSPARENT, "CHS_COLOUR_UNKNOWN": UNKNOWN}
    return [names[v] if v in names else int(v, 0) for v in m.group(1).replace(" ", "").split(",") if v]


def check_internal(sections, findings):
    """profile_internal.h: the GUIDANCE guess must be bmw-6wa's box and buffer, the 1.5.2 tones the common "Tones" row."""
    rel = os.path.relpath(INTERNAL, ROOT)
    with open(INTERNAL, encoding="utf-8") as f:
        lines = strip_code(f.read()).splitlines()
    want = {"CHS_PROFILE_GUESS": sections.get("bmw-6wa", ""), "CHS_PROFILE_TONES_152": ""}
    tones_row = [l for l in sections.get(COMMON, "").splitlines() if l.startswith("| Tones |")]
    for lineno, line in enumerate(lines, 1):
        m = re.match(r"#define\s+(CHS_PROFILE_GUESS\w*|CHS_PROFILE_TONES_152)\s+(.*)", line)
        if not m:
            continue
        if m.group(1) == "CHS_PROFILE_TONES_152":
            if not tones_row:
                findings.append("%s:%d: no \"Tones\" row in %s" % (rel, lineno, COMMON))
                continue
            got = palette_numbers(m.group(2))
            row = [int(v) for v in re.findall(r"(?:route|context|effect) (\d+)", tones_row[0])]
            if got != row:
                findings.append("%s:%d: tones %s, FAMILIES.md \"Tones\" row says %s" % (rel, lineno, got, row))
            continue
        allowed = numbers(want["CHS_PROFILE_GUESS"])
        for value in sorted(numbers(m.group(2))):
            if value and value not in allowed:
                findings.append("%s:%d: value %d of %s not in FAMILIES.md bmw-6wa" % (rel, lineno, value, m.group(1)))


def check_file(path, sections, findings, tables, seen):
    """Check one profile file. Lines are kept in step: strip_code keeps line numbers."""
    with open(path, encoding="utf-8") as f:
        original = f.read().splitlines()
    with open(path, encoding="utf-8") as f:
        code = strip_code(f.read()).splitlines()
    rel = os.path.relpath(path, ROOT)
    family = None
    display = None
    table_numbers = set()
    for lineno, (raw, line) in enumerate(zip(original, code), 1):
        m = re.search(r"\[CHS_DISPLAY_(\w+)\]\s*=", line)
        if m:
            display = m.group(1)
        m = re.search(r"\.(palette_day|palette_night)\s*=", line)
        if m and family is not None:
            got = palette_numbers(line)
            want = tables.get((family, display))
            which = m.group(1)[len("palette_"):]
            if want is None:
                if got and any(got):
                    findings.append("%s:%d: %s %s has a colour table, HUD_COLOURS.md has none for it"
                                    % (rel, lineno, family, display))
            elif got == want[which]:
                seen.add((family, display))
            else:
                findings.append("%s:%d: %s %s %s differs from tools/hud_colours.py: %s"
                                % (rel, lineno, family, display, which,
                                   " ".join("%08X" % v for v in want[which])))
            continue
        m = re.search(r'\.family\s*=\s*"([^"]*)"', raw)
        if m:
            family = m.group(1)
            display = None
            table_numbers, found = family_numbers(sections, family)
            if not found:
                findings.append("%s:%d: family %s has no section in FAMILIES.md" % (rel, lineno, family))
            continue
        if family is None:
            continue
        allowed = set()
        for key, values in ALLOWED.items():
            if re.search(r"\b%s\b" % key, line):
                allowed |= values
        for value in sorted(numbers(line)):
            if value == 0 or value in allowed or value in table_numbers:
                continue
            findings.append("%s:%d: value %d not in FAMILIES.md for %s: %s"
                            % (rel, lineno, value, family, raw.strip()))


def main():
    sections = read_sections(FAMILIES)
    findings = []
    paths = sorted(glob.glob(PROFILE_GLOB))
    if not paths:
        print("check_profiles: no src/profile/*.c files", file=sys.stderr)
        return 1
    tables = colour_tables()
    seen = set()
    for path in paths:
        check_file(path, sections, findings, tables, seen)
    for key in sorted(set(tables) - seen):
        findings.append("src/profile: %s %s has no colour table, tools/hud_colours.py has one" % key)
    check_internal(sections, findings)
    for finding in findings:
        print(finding)
    if findings:
        print("check_profiles: %d finding(s)" % len(findings))
        return 1
    print("check_profiles: %d file(s) checked, every number has a FAMILIES.md row, %d colour table(s) match docs/HUD_COLOURS.md"
          % (len(paths), len(tables)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
