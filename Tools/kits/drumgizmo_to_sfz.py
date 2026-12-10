#!/usr/bin/env python3
# RiffForge - a riff-based guitar recorder
# Copyright (C) 2026 Marcus Elliott
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Mixes a multi-microphone DrumGizmo kit down to a stereo SFZ kit with FLAC samples.

    python3 drumgizmo_to_sfz.py <kit folder> <drumkit.xml> <midimap.xml> <out folder> <name>

Every hit of every instrument is mixed from its microphones to stereo (MIX below: level and
pan per microphone, drummer's perspective). Microphones that aren't the instrument's own
("main" in the kit file) are turned down (BLEED), like DrumGizmo's bleed control. Hits are
sorted by how hard they were played and spread over the velocity range; neighbouring hits share a
band and one is picked at random each time (no machine-gun repeats). The hi-hat group chokes.
"""
import os, sys, math, argparse, glob
import xml.etree.ElementTree as ET
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import soundfile as sf

# microphone: (level dB, pan -1 left .. +1 right, polarity). Drummer's perspective.
# The CrocellKit's overheads are named from the audience's side, so they're swapped here.
MIX = {
    'AmbLeft':      (-8.0, -1.0, 1), 'AmbRight':    (-8.0, 1.0, 1),
    'OHLeft':       (-3.0, 0.85, 1), 'OHRight':     (-3.0, -0.85, 1), 'OHCenter': (-6.0, 0.0, 1),
    'Hihat':        (1.5, -0.45, 1), 'Ride':        (3.0, 0.45, 1),
    'SnareTop':     (4.0, 0.0, 1), 'SnareBottom':   (-5.0, 0.0, -1),   # the bottom mic is in reverse polarity
    'Tom1':         (-7.0, -0.15, 1), 'Tom2':       (-7.0, 0.1, 1),
    'FTom1':        (3.0, 0.35, 1), 'FTom2':        (3.0, 0.5, 1),
    'KDrumInside':  (0.0, 0.0, 1), 'KDrumOutside':  (-3.0, 0.0, 1),
}
# (balanced against the Black Freitag kit's own mix: kick a little over the snare, toms up
# front, hi-hats and ride about 11-12 dB under it, crashes about 7 dB under)
BLEED = -12.0          # dB on microphones that aren't the instrument's own
HITS_PER_BAND = 3      # hits picked at random from, per velocity band
TAIL_DB = -72.0        # the ring-out is cut (with a short fade) below this
HIHAT_GROUP = 1


def pan_gains(p):
    a = (p + 1.0) * math.pi / 4.0
    return math.cos(a), math.sin(a)


def render(job):
    """Mixes one hit to stereo and writes it. Returns (out file, peak, frames)."""
    files, mains, out_path, gain = job
    cache = {}
    st = None
    for channel, (file, filechannel) in files.items():
        if channel not in MIX:
            continue
        if file not in cache:
            cache[file] = sf.read(file, dtype='float32', always_2d=True)
        audio, sr = cache[file]
        x = audio[:, filechannel - 1]
        level, pan, pol = MIX[channel]
        if channel not in mains:
            level += BLEED
        g = 10 ** (level / 20.0) * pol * gain
        gl, gr = pan_gains(pan)
        if st is None:
            st = np.zeros((len(x), 2), dtype=np.float32)
        n = min(len(x), len(st))
        st[:n, 0] += x[:n] * g * gl
        st[:n, 1] += x[:n] * g * gr
    # cut the silence after the ring-out
    env = np.max(np.abs(st), axis=1)
    peak = float(env.max()) if len(env) else 0.0
    thr = peak * 10 ** (TAIL_DB / 20.0)
    above = np.nonzero(env > thr)[0]
    end = min(len(st), (int(above[-1]) if len(above) else 0) + int(0.05 * sr))
    st = st[:end]
    fade = min(len(st), int(0.03 * sr))
    if fade > 0:
        st[-fade:] *= np.linspace(1, 0, fade, dtype=np.float32)[:, None]
    return out_path, st, sr, peak


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('kit'); ap.add_argument('drumkit'); ap.add_argument('midimap'); ap.add_argument('out'); ap.add_argument('name')
    ap.add_argument('--jobs', type=int, default=2)
    a = ap.parse_args()
    kit = ET.parse(os.path.join(a.kit, a.drumkit)).getroot()
    notes = {}
    for m in ET.parse(os.path.join(a.kit, a.midimap)).getroot():
        notes.setdefault(m.get('instr'), []).append(int(m.get('note')))

    instruments = []   # (name, group, mains, [(power, {channel: (file, filechannel)})])
    for ins in kit.find('instruments'):
        name, group = ins.get('name'), ins.get('group')
        mains = {cm.get('in') for cm in ins.findall('channelmap') if cm.get('main') == 'true'}
        ifile = os.path.join(a.kit, ins.get('file'))
        base = os.path.dirname(ifile)
        hits = []
        for smp in ET.parse(ifile).getroot().find('samples'):
            files = {af.get('channel'): (os.path.join(base, af.get('file')), int(af.get('filechannel'))) for af in smp.findall('audiofile')}
            hits.append((float(smp.get('power')), files))
        hits.sort(key=lambda h: h[0])
        instruments.append((name, group, mains, hits))

    os.makedirs(os.path.join(a.out, 'samples'), exist_ok=True)
    jobs, meta = [], []
    for name, group, mains, hits in instruments:
        if name not in notes:
            continue
        for i, (power, files) in enumerate(hits):
            out = 'samples/%s/%s-%02d.flac' % (name, name, i + 1)
            os.makedirs(os.path.join(a.out, os.path.dirname(out)), exist_ok=True)
            jobs.append((files, mains, out, 1.0))
            meta.append((name, i, power))

    # pass 1: mix everything (floats in memory per file, written after the level is known)
    rendered = {}
    peak = 0.0
    with ProcessPoolExecutor(a.jobs) as ex:
        for k, (out, st, sr, pk) in enumerate(ex.map(render, jobs, chunksize=4)):
            rendered[out] = (st, sr)
            peak = max(peak, float(np.max(np.abs(st))) if len(st) else 0.0)
            if k % 100 == 0:
                print('mixed %d of %d' % (k, len(jobs)), flush=True)
    gain = 10 ** (-1.0 / 20.0) / peak   # the loudest hit of the kit at -1 dBFS
    for out, (st, sr) in rendered.items():
        sf.write(os.path.join(a.out, out), np.clip(st * gain, -1, 1), sr, subtype='PCM_16')

    # the SFZ: velocity bands by loudness (power in dB, spread evenly), random pick within a band
    lines = ['// %s' % a.name,
             '// Mixed down to stereo from the DrumGizmo kit by RiffForge (Tools/kits/drumgizmo_to_sfz.py).',
             '']
    for name, group, mains, hits in instruments:
        if name not in notes or not hits:
            continue
        db = [10 * math.log10(max(p, 1e-12)) for p, _ in hits]
        lo, hi = db[0], db[-1]
        nb = max(1, int(math.ceil(len(hits) / HITS_PER_BAND)))
        bands = [[] for _ in range(nb)]
        for i in range(len(hits)):
            bands[min(nb - 1, i * nb // len(hits))].append(i)
        # each band's top velocity: where its loudest hit sits on the loudness scale
        tops = []
        for b in bands:
            pos = (db[b[-1]] - lo) / (hi - lo) if hi > lo else 1.0
            tops.append(max(1, min(127, int(round(1 + 126 * pos)))))
        tops[-1] = 127
        for k in range(1, nb):
            tops[k] = max(tops[k], tops[k - 1] + 1)
        tops = [min(127, t) for t in tops]
        prev = 0
        for b, top in zip(bands, tops):
            if top <= prev:
                continue
            for j, i in enumerate(b):
                for note in notes[name]:
                    r = ['<region>', 'sample=samples/%s/%s-%02d.flac' % (name, name, i + 1), 'key=%d' % note, 'lovel=%d hivel=%d' % (prev + 1, top)]
                    if len(b) > 1:
                        r.append('lorand=%.4f hirand=%.4f' % (j / len(b), (j + 1) / len(b)))
                    r.append('amp_veltrack=40 loop_mode=one_shot')
                    if group == 'hihat':
                        r.append('group=%d off_by=%d off_mode=normal ampeg_release=0.08' % (HIHAT_GROUP, HIHAT_GROUP))
                    lines.append(' '.join(r))
            prev = top
    open(os.path.join(a.out, a.name + '.sfz'), 'w').write('\n'.join(lines) + '\n')
    print('kit gain %.2f dB; %d hits' % (20 * math.log10(gain), len(jobs)))


if __name__ == '__main__':
    main()
