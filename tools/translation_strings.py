#!/usr/bin/env python3
"""Lists every interface text marked TR ("...") in Source/ into Resources/Translations/_template.txt,
the starting point for a new language: copy it to <code>.txt, fill in each translation, and set the
language and countries lines. Run it after adding or changing interface text (the tests check the
template and every language file have all of it)."""
import os, re, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
src = os.path.join(root, 'Source')
literal = re.compile(r'"((?:[^"\\]|\\.)*)"')

def texts_in(code):
    """The English of each TR (...): its string literals up to the first comma or bracket outside them."""
    out = []
    for m in re.finditer(r'\bTR\s*\(', code):
        i, parts = m.end(), []
        while i < len(code):
            while i < len(code) and code[i] in ' \t\r\n': i += 1
            lm = literal.match(code, i)
            if not lm: break
            parts.append(lm.group(1)); i = lm.end()
        if parts: out.append(''.join(parts))
    return out

def all_texts():
    seen, order = set(), []
    for name in sorted(os.listdir(src)):
        if not name.endswith(('.cpp', '.h', '.mm')) or name == 'Translate.h': continue
        for t in texts_in(open(os.path.join(src, name), encoding='utf-8').read()):
            if t not in seen: seen.add(t); order.append(t)
    return order

if __name__ == '__main__':
    texts = all_texts()
    path = os.path.join(root, 'Resources', 'Translations', '_template.txt')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('language: (the language\'s name, in that language)\ncountries: (two-letter codes, e.g. nl be)\n\n')
        for t in texts: f.write('"%s" = ""\n' % t)
    print('%d texts -> %s' % (len(texts), os.path.relpath(path, root)), file=sys.stderr)
