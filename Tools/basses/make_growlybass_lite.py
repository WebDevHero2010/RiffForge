#!/usr/bin/env python3
# RiffForge - a riff-based guitar recorder
# Copyright (C) 2026 Marcus Elliott
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Makes the Virtual Bassist's built-in bass, "Growlybass Lite", from Karoryfer Samples' Growlybass
(CC0, https://github.com/sfzinstruments/karoryfer.growlybass):

    python3 make_growlybass_lite.py <growlybass folder> <out folder>

It keeps Karoryfer's own "dirty" mapping (sustained notes, four velocity layers, plus the string
noise when a note is let go) with two of the four round robins, sustains shortened to SUSTAIN
seconds with a fade, as 16-bit FLAC: about a tenth of the size. The full library is a download.
"""
import os, re, sys
import numpy as np
import soundfile as sf

SUSTAIN = 3.2      # seconds kept of each sustained note (riffs rarely hold a bass note longer)
FADE = 0.6         # the last part fades out
KEEP_RR = {1, 2}   # round robins kept (of 4 for sustains, 5 for releases)


def parse(path):
    """Flattens an SFZ file into regions (each with its group's opcodes)."""
    text = open(path, encoding='latin-1').read()
    text = re.sub(r'//[^\n]*', '', text)
    regions, group, cur, where = [], {}, None, None
    for tok in re.findall(r'<\w+>|[^\s=<>]+=[^\s<>]*(?:\s+(?![^\s=<>]+=)[^\s<>]+)*', text):
        if tok.startswith('<'):
            if cur is not None:
                regions.append(cur)
            cur = None
            if tok == '<group>':
                group, where = {}, 'group'
            elif tok == '<region>':
                cur, where = dict(group), 'region'
            else:
                where = None
            continue
        k, v = tok.split('=', 1)
        if where == 'group':
            group[k] = v
        elif where == 'region':
            cur[k] = v
    if cur is not None:
        regions.append(cur)
    return regions


def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(os.path.join(out, 'samples'), exist_ok=True)
    regions = parse(os.path.join(src, 'growlybass_dirty.sfz'))
    kept, written = [], set()
    for r in regions:
        sample = r.get('sample', '').replace('\\', '/')
        m = re.search(r'_rr(\d)\.wav$', sample)
        if not m or int(m.group(1)) not in KEEP_RR or not (sample.startswith('sustain/') or sample.startswith('release/')):
            continue
        rr = int(m.group(1))
        name = os.path.basename(sample)[:-4] + '.flac'
        dst = os.path.join(out, 'samples', name)
        if name not in written:
            x, sr = sf.read(os.path.join(src, sample), dtype='float32')
            if sample.startswith('sustain/'):
                n = int(SUSTAIN * sr)
                x = x[:n].copy()
                f = min(len(x), int(FADE * sr))
                x[-f:] *= np.linspace(1.0, 0.0, f, dtype=np.float32) ** 2
            sf.write(dst, x, sr, subtype='PCM_16')
            written.add(name)
        r = dict(r)
        r['sample'] = 'samples/' + name
        # two round robins instead of four (or five): each gets half the random range
        for k in ('lorand', 'hirand', 'seq_length', 'seq_position'):
            r.pop(k, None)
        r['lorand'] = '0' if rr == min(KEEP_RR) else '0.5'
        r['hirand'] = '0.5' if rr == min(KEEP_RR) else '1'
        kept.append(r)
    order = ['sample', 'trigger', 'lokey', 'hikey', 'pitch_keycenter', 'lovel', 'hivel', 'lorand', 'hirand']
    lines = ['// Growlybass Lite: Karoryfer Samples\' Growlybass (CC0), its "dirty" mapping with two of the',
             '// round robins and shortened sustains. Made by RiffForge\'s Tools/basses/make_growlybass_lite.py.',
             '// The low E string is note 40 (E2), as Karoryfer maps it: an octave above concert pitch.', '']
    for r in kept:
        ops = [k + '=' + r[k] for k in order if k in r] + [k + '=' + v for k, v in r.items() if k not in order]
        lines.append('<region> ' + ' '.join(ops))
    open(os.path.join(out, 'Growlybass Lite.sfz'), 'w').write('\n'.join(lines) + '\n')
    total = sum(os.path.getsize(os.path.join(out, 'samples', f)) for f in os.listdir(os.path.join(out, 'samples')))
    print('%d regions, %d samples, %.1f MB' % (len(kept), len(written), total / 1e6))


if __name__ == '__main__':
    main()
