#!/usr/bin/env python3
# RiffForge - a riff-based guitar recorder
# Copyright (C) 2026 Marcus Elliott
# SPDX-License-Identifier: AGPL-3.0-or-later
"""
Turns a SoundFont 2 drum kit (.sf2) into an SFZ kit with FLAC samples, for RiffForge's
sample engine (sfizz), which doesn't read .sf2.

    python3 sf2_to_sfz.py <kit.sf2> <out folder> <name> [--bank 128 --preset 0]

What's kept from each instrument zone: its key and velocity ranges, sample (stereo pairs
are joined into one stereo file), tuning (coarse/fine, root key, key tracking), pan, level
(initialAttenuation), choke group (exclusiveClass) and volume envelope.
"""
import struct, sys, os, math, argparse
import numpy as np
import soundfile as sf

GEN = {0: 'startAddrsOffset', 1: 'endAddrsOffset', 4: 'startAddrsCoarseOffset', 12: 'endAddrsCoarseOffset',
       17: 'pan', 33: 'delayVolEnv', 34: 'attackVolEnv', 35: 'holdVolEnv', 36: 'decayVolEnv', 37: 'sustainVolEnv',
       38: 'releaseVolEnv', 41: 'instrument', 43: 'keyRange', 44: 'velRange', 48: 'initialAttenuation',
       51: 'coarseTune', 52: 'fineTune', 53: 'sampleID', 54: 'sampleModes', 56: 'scaleTuning', 57: 'exclusiveClass',
       58: 'overridingRootKey'}
RANGES = {'keyRange', 'velRange'}
SIGNED = {'pan', 'delayVolEnv', 'attackVolEnv', 'holdVolEnv', 'decayVolEnv', 'releaseVolEnv', 'coarseTune', 'fineTune',
          'startAddrsOffset', 'endAddrsOffset', 'startAddrsCoarseOffset', 'endAddrsCoarseOffset'}


def chunks(data, start, end):
    p = start
    while p + 8 <= end:
        cid, size = data[p:p + 4], struct.unpack('<I', data[p + 4:p + 8])[0]
        yield cid, p + 8, size
        p += 8 + size + (size & 1)


def read_sf2(path):
    data = open(path, 'rb').read()
    assert data[:4] == b'RIFF' and data[8:12] == b'sfbk', 'not a SoundFont 2 file'
    lists = {}
    for cid, at, size in chunks(data, 12, len(data)):
        if cid == b'LIST':
            lists[data[at:at + 4]] = (at + 4, at + size)
    smpl = None
    for cid, at, size in chunks(data, *lists[b'sdta']):
        if cid == b'smpl':
            smpl = np.frombuffer(data[at:at + size], dtype='<i2')
    p = {}
    for cid, at, size in chunks(data, *lists[b'pdta']):
        p[cid.decode()] = data[at:at + size]

    def recs(name, fmt):
        n = struct.calcsize(fmt)
        return [struct.unpack(fmt, p[name][i:i + n]) for i in range(0, len(p[name]), n)]

    phdr = recs('phdr', '<20sHHHIII')
    pbag = recs('pbag', '<HH')
    pgen = recs('pgen', '<HH')
    inst = recs('inst', '<20sH')
    ibag = recs('ibag', '<HH')
    igen = recs('igen', '<HH')
    shdr = recs('shdr', '<20sIIIIIBbHH')

    def gens(glist, a, b):
        out = {}
        for oper, amount in glist[a:b]:
            name = GEN.get(oper)
            if name is None:
                continue
            if name in RANGES:
                out[name] = (amount & 0xff, amount >> 8)
            elif name in SIGNED:
                out[name] = amount - 65536 if amount >= 32768 else amount
            else:
                out[name] = amount
        return out

    def zones(hdr_bag_index, next_bag_index, bags, glist):
        zs = []
        for b in range(hdr_bag_index, next_bag_index):
            zs.append(gens(glist, bags[b][0], bags[b + 1][0]))
        return zs

    presets = []
    for i in range(len(phdr) - 1):
        name = phdr[i][0].split(b'\0')[0].decode('latin-1')
        presets.append(dict(name=name, preset=phdr[i][1], bank=phdr[i][2], zones=zones(phdr[i][3], phdr[i + 1][3], pbag, pgen)))
    instruments = []
    for i in range(len(inst) - 1):
        name = inst[i][0].split(b'\0')[0].decode('latin-1')
        instruments.append(dict(name=name, zones=zones(inst[i][1], inst[i + 1][1], ibag, igen)))
    samples = []
    for s in shdr[:-1]:
        samples.append(dict(name=s[0].split(b'\0')[0].decode('latin-1'), start=s[1], end=s[2], loopStart=s[3], loopEnd=s[4],
                            rate=s[5], pitch=s[6], correction=s[7], link=s[8], type=s[9]))
    return presets, instruments, samples, smpl


def tc_to_sec(tc):
    return 0.0 if tc <= -12000 else 2.0 ** (tc / 1200.0)


def merge(global_zone, zone):
    z = dict(global_zone)
    z.update(zone)
    return z


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('sf2'); ap.add_argument('out'); ap.add_argument('name')
    ap.add_argument('--bank', type=int, default=None); ap.add_argument('--preset', type=int, default=None)
    a = ap.parse_args()
    presets, instruments, samples, smpl = read_sf2(a.sf2)
    preset = next(p for p in presets if (a.bank is None or p['bank'] == a.bank) and (a.preset is None or p['preset'] == a.preset))
    os.makedirs(os.path.join(a.out, 'samples'), exist_ok=True)

    written = {}   # (left id, right id, left pan, right pan) or (id,) -> file name

    def pcm(x):
        return smpl[x['start']:x['end']].astype(np.float32) / 32768.0

    def place(sig, pan):
        # SoundFont pan (-500..500) with the constant-power law SoundFont players use
        a = (max(-500, min(500, pan)) + 500) / 1000.0 * math.pi / 2
        return sig * math.cos(a), sig * math.sin(a)

    def safe(name):
        return ''.join(c if c.isalnum() or c in '-_' else '_' for c in name)

    def write(key, base, audio, rate):
        if key in written:
            return written[key]
        fname = 'samples/%s.flac' % safe(base)
        i = 2
        while fname in written.values():
            fname = 'samples/%s_%d.flac' % (safe(base), i); i += 1
        sf.write(os.path.join(a.out, fname), audio, rate, subtype='PCM_16')
        written[key] = fname
        return fname

    def stereo_file(lid, rid, lpan, rpan):
        l, r = pcm(samples[lid]), pcm(samples[rid])
        n = min(len(l), len(r))
        ll, lr = place(l[:n], lpan)
        rl, rr = place(r[:n], rpan)
        # a hard-left/hard-right pair comes out unchanged (cos 0 = 1); narrower pans move it in
        audio = np.stack([ll + rl, lr + rr], axis=1)
        base = samples[lid]['name']
        base = base[:-1] if base[-1:] in 'LR' else base
        return write((lid, rid, lpan, rpan), base, audio, samples[lid]['rate'])

    def mono_file(sid):
        return write((sid,), samples[sid]['name'], pcm(samples[sid]), samples[sid]['rate'])

    lines = ['// %s' % a.name,
             '// Converted from the SoundFont "%s" by RiffForge (Tools/kits/sf2_to_sfz.py):' % os.path.basename(a.sf2),
             '// the same samples and mapping, in SFZ form. Stereo sample pairs are joined into one file.',
             '']
    pglobal = {}
    regions = 0
    for pz in preset['zones']:
        if 'instrument' not in pz:
            pglobal = pz
            continue
        pzone = merge(pglobal, pz)
        ins = instruments[pzone['instrument']]
        iglobal = {}
        izones = []
        for iz in ins['zones']:
            if 'sampleID' not in iz:
                iglobal = iz
                continue
            izones.append(merge(iglobal, iz))
        used = set()
        for zi, z in enumerate(izones):
            if zi in used:
                continue
            sid = z['sampleID']
            s = samples[sid]
            stereo = False
            if s['type'] in (2, 4):
                # find the other half: same keys and velocities, the linked sample
                mate = next((j for j, o in enumerate(izones) if j != zi and j not in used and o['sampleID'] == s['link']
                             and o.get('keyRange') == z.get('keyRange') and o.get('velRange') == z.get('velRange')), None)
                if mate is not None:
                    used.add(mate)
                    o = izones[mate]
                    left, right = (z, o) if s['type'] == 4 else (o, z)
                    fname = stereo_file(left['sampleID'], right['sampleID'], left.get('pan', -500), right.get('pan', 500))
                    stereo = True
            if not stereo:
                fname = mono_file(sid)
            klo, khi = z.get('keyRange', (0, 127))
            vlo, vhi = z.get('velRange', (0, 127))
            pk = pzone.get('keyRange', (0, 127)); pv = pzone.get('velRange', (0, 127))
            klo, khi = max(klo, pk[0]), min(khi, pk[1]); vlo, vhi = max(vlo, pv[0]), min(vhi, pv[1])
            if klo > khi or vlo > vhi:
                continue
            root = z.get('overridingRootKey', s['pitch'] if s['pitch'] <= 127 else 60)
            tune = (z.get('coarseTune', 0) + pzone.get('coarseTune', 0)) * 100 + z.get('fineTune', 0) + pzone.get('fineTune', 0) + s['correction']
            att = (z.get('initialAttenuation', 0) + pzone.get('initialAttenuation', 0)) / 10.0
            r = ['<region>', 'sample=%s' % fname, 'lokey=%d hikey=%d' % (klo, khi), 'lovel=%d hivel=%d' % (max(1, vlo), vhi),
                 'pitch_keycenter=%d' % root]
            keytrack = z.get('scaleTuning', 100)
            if keytrack != 100: r.append('pitch_keytrack=%d' % keytrack)
            if tune: r.append('tune=%d' % tune)
            if att: r.append('volume=%.2f' % -att)
            pan = (0 if stereo else z.get('pan', 0)) + pzone.get('pan', 0)   # a pair's pans are in its file
            if pan: r.append('pan=%.1f' % (pan / 5.0))
            ex = z.get('exclusiveClass', 0)
            if ex: r.append('group=%d off_by=%d off_mode=fast' % (ex, ex))
            if 'attackVolEnv' in z: r.append('ampeg_attack=%.4f' % tc_to_sec(z['attackVolEnv']))
            if 'holdVolEnv' in z: r.append('ampeg_hold=%.4f' % tc_to_sec(z['holdVolEnv']))
            if 'decayVolEnv' in z: r.append('ampeg_decay=%.4f' % tc_to_sec(z['decayVolEnv']))
            if 'sustainVolEnv' in z: r.append('ampeg_sustain=%.2f' % (100.0 * 10 ** (-z['sustainVolEnv'] / 200.0)))
            r.append('ampeg_release=%.4f' % (tc_to_sec(z['releaseVolEnv']) if 'releaseVolEnv' in z else 0.001))
            r.append('loop_mode=one_shot')   # a drum hit plays out whatever the note-off does
            lines.append(' '.join(r))
            regions += 1
    open(os.path.join(a.out, a.name + '.sfz'), 'w').write('\n'.join(lines) + '\n')
    print('%d regions, %d sample files' % (regions, len(written)))


if __name__ == '__main__':
    main()
