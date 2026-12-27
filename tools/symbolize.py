# Temporary: name offsets in a Windows RiffForge.exe from a linker map. Checks the rebuilt exe's
# .text matches the tested one first.
import sys, struct, bisect, hashlib
def sections(path):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt = struct.unpack_from('<H', d, pe + 20)[0]
    out = {}
    for i in range(n):
        o = pe + 24 + opt + 40 * i
        name = d[o:o+8].rstrip(b'\0').decode()
        vsize, va, rsize, raw = struct.unpack_from('<IIII', d, o + 8)
        out[name] = (va, d[raw:raw + min(vsize, rsize)])
    return out
tested, rebuilt, mapf = sys.argv[1:4]
offs = [int(x, 16) for x in sys.argv[4:]]
a, b = sections(tested), sections(rebuilt)
ta, tb = a['.text'], b['.text']
same = ta[0] == tb[0] and len(ta[1]) == len(tb[1])
diff = sum(1 for x, y in zip(ta[1], tb[1]) if x != y) if same else -1
print(f"tested .text va {ta[0]:#x} size {len(ta[1])}; rebuilt va {tb[0]:#x} size {len(tb[1])}; differing bytes {diff}")
syms = []
inpub = False
for line in open(mapf, encoding='latin-1'):
    if 'Publics by Value' in line or 'Static symbols' in line: inpub = True; continue
    p = line.split()
    if inpub and len(p) >= 4 and ':' in p[0]:
        try: rva = int(p[2], 16) - 0x140000000
        except ValueError: continue
        if 0 < rva < 0x10000000: syms.append((rva, p[1]))
syms.sort()
keys = [s[0] for s in syms]
for o in offs:
    i = bisect.bisect_right(keys, o) - 1
    s = syms[i] if i >= 0 else (0, '?')
    print(f"+{o:#x}  = {s[1]} +{o - s[0]:#x}   {s[1]}")
