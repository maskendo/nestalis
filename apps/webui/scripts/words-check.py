#!/usr/bin/env python3
"""Every text of the interface has its translation: looks for the texts in the code (t ('…'), the
shapes' names and measures, the labels of tables written as data) and in src/words.ts. The ones
missing there but known to the desktop program (apps/gui/i18n/translations.tsv) are written to
src/deskwords.json; the rest are listed, and the check fails."""
import glob, json, os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, '..', 'src')
LIT = r"'((?:[^'\\]|\\.)*)'"
keys = set()
for f in glob.glob(src + '/**/*.ts*', recursive=True):
    text = open(f, encoding='utf-8').read()
    if f.endswith('words.ts'):
        continue
    keys |= set(re.findall(r"\bt\(" + LIT, text))
    # t (condition ? 'one' : 'other')
    for call in re.findall(r"\bt\([^()']*\?[^()]*\)", text):
        keys |= set(re.findall(LIT, call))
    if f.endswith('shapes.ts'):
        for m in re.finditer(r"\b(?:mm|count)\(" + LIT, text):
            keys.add(m[1])
        for m in re.finditer(r"S\(\d, '\w+', " + LIT + r",\s*" + LIT, text):
            keys |= {m[1], m[2]}
        keys |= set(re.findall(LIT, re.search(r'GROUPS = \[(.*?)\]', text, re.S)[1]))
        keys.add('Angle')
    if f.endswith('MachineDialogs.tsx'):
        keys |= set(re.findall(r"(?:label|title): " + LIT, text))
keys = {k.replace("\\'", "'") for k in keys if k.strip()}
table = {l.split(' | ')[0] for l in open(os.path.join(src, 'words.ts'), encoding='utf-8').read().split('`')[1].split('\n') if l.strip()}
desk, langs = {}, None
for line in open(os.path.join(here, '..', '..', 'gui', 'i18n', 'translations.tsv'), encoding='utf-8'):
    line = line.rstrip('\n')
    if not line or line.startswith('#'):
        continue
    cols = line.split('\t')
    if langs is None:
        langs = cols
        continue
    desk[cols[0]] = cols
out = {}
# The cutting tables' names come from the engine.
for name in re.findall(r'tables?.push_back|"((?:Fibre|CO2|Air|Oxy|Abrasive)[^"]*)"', open(os.path.join(here, '..', '..', '..', 'src', 'CutTable.cpp'), encoding='utf-8').read()):
    if name:
        keys.add(name)
missing = []
for k in sorted(keys - table):
    if k in desk and all(desk[k][1:5]):
        for lang, word in zip(langs[1:], desk[k][1:]):
            out.setdefault(lang, {})[k] = word.replace('\\n', '\n')
    else:
        missing.append(k)
json.dump(out, open(os.path.join(src, 'deskwords.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0, sort_keys=True)
unused = sorted(table - keys)
print(f'{len(keys)} texts, {len(table)} in words.ts, {len(out.get("es", {}))} from the desktop program')
if unused:
    print('not used any more:', *unused, sep='\n  ')
if missing:
    print('without translation:', *missing, sep='\n')
    sys.exit(1)
