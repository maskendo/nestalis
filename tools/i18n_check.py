#!/usr/bin/env python3
"""Checks the translations of Nestalis's user interface.

    python3 tools/i18n_check.py            # the built-in table
    python3 tools/i18n_check.py it.tsv     # a community file (see docs/TRANSLATING.md)

It tells, for each language:
  * how many texts it has translated, of all the table's;
  * the texts whose translation lost or added a placeholder (%1, %2...): those show wrong numbers;
  * the texts whose keyboard shortcut mark (&) went missing.
And, for the built-in table, the texts the code asks for (T ("...")) that the table does not have.

Exit status 1 when a placeholder is wrong (a real fault), 0 otherwise.
"""
import os
import re
import sys

ROOT = os.path.dirname (os.path.dirname (os.path.abspath (__file__)))
TABLE = os.path.join (ROOT, "apps", "gui", "i18n", "translations.tsv")
SOURCES = os.path.join (ROOT, "apps", "gui")
PLACEHOLDER = re.compile (r"%(\d+)")


def read (path):
    header, rows = None, []
    with open (path, encoding="utf-8") as f:
        for line in f.read ().split ("\n"):
            if not line or line.startswith ("#"):
                continue
            cells = line.split ("\t")
            if header is None:
                header = [c.strip () for c in cells]
            else:
                rows.append (cells)
    return header or [], rows


def code_texts ():
    """Every T ("...") of the interface's sources, with adjacent literals joined."""
    literal = r'"((?:[^"\\]|\\.)*)"'
    call = re.compile (r"\bT\s*\(\s*((?:" + literal + r"\s*)+)\)")
    found = set ()
    for name in os.listdir (SOURCES):
        if name.endswith (".cpp"):
            with open (os.path.join (SOURCES, name), encoding="utf-8") as f:
                for m in call.finditer (f.read ()):
                    found.add ("".join (re.findall (literal, m.group (1))))
    return found


def main ():
    path = sys.argv[1] if len (sys.argv) > 1 else TABLE
    header, rows = read (path)
    if not header or header[0] != "en":
        print (f"{path}: the first line that is not a note must be the header, starting with 'en'")
        return 1
    faults = 0
    for column, code in enumerate (header[1:], start=1):
        done, bad_places, bad_amp = 0, [], []
        for cells in rows:
            english = cells[0]
            shown = cells[column] if column < len (cells) else ""
            if not shown:
                continue
            done += 1
            if sorted (PLACEHOLDER.findall (english)) != sorted (PLACEHOLDER.findall (shown)):
                bad_places.append ((english, shown))
            if "&" in english.replace ("&&", "") and "&" not in shown and code != "zh":
                bad_amp.append ((english, shown))
        print (f"{code}: {done} of {len (rows)} texts translated ({100.0 * done / max (1, len (rows)):.0f} %)")
        for english, shown in bad_places:
            print (f"  placeholders differ: {english!r} -> {shown!r}")
        for english, shown in bad_amp[:20]:
            print (f"  no & shortcut: {english!r} -> {shown!r}")
        faults += len (bad_places)
    if path == TABLE:
        keys = {cells[0] for cells in rows}
        asked = sorted (t for t in code_texts () if t not in keys and re.search (r"[A-Za-z]{3}", t) and not t.startswith ("<"))
        if asked:
            print (f"texts in the code not in the table ({len (asked)}; they show in English):")
            for t in asked:
                print (f"  {t!r}")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit (main ())
