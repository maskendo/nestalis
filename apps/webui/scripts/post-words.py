#!/usr/bin/env python3
"""The postprocessors' names and descriptions in every language, taken from the desktop program's
translations (apps/gui/i18n/translations.tsv): writes src/postwords.json. Run it again when the
built-in postprocessors (src/PostProcessor.cpp) change."""
import json, os, re
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.normpath(os.path.join(here, '..', '..', '..'))
src = open(os.path.join(root, 'src', 'PostProcessor.cpp'), encoding='utf-8').read()
# String literals, those written over several lines joined ("a " "b" is "a b").
literal = r'"((?:[^"\\]|\\.)*)"'
joined = re.sub(r'"\s*\n\s*"', '', src)
unescape = lambda m: bytes(m, 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8')
literals = set(unescape(m) for m in re.findall(literal, joined)) | set(unescape(m) for m in re.findall(literal, src))
langs, out = None, {}
for line in open(os.path.join(root, 'apps', 'gui', 'i18n', 'translations.tsv'), encoding='utf-8'):
    line = line.rstrip('\n')
    if not line or line.startswith('#'):
        continue
    cols = line.split('\t')
    if langs is None:
        langs = cols
        continue
    if cols[0] in literals and len(cols[0]) > 3:
        for lang, text in zip(langs[1:], cols[1:]):
            if text:
                out.setdefault(lang, {})[cols[0]] = text.replace('\\n', '\n')
json.dump(out, open(os.path.join(here, '..', 'src', 'postwords.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0, sort_keys=True)
print({k: len(v) for k, v in out.items()})
