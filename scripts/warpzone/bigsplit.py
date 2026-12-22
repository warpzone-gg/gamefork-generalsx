# Split a BIGF archive into parts of at most LIMIT bytes (disjoint entries), or keep only the first N entries.
import struct, sys, os
LIMIT = 60 << 20
def read(path):
    f = open(path, 'rb'); h = f.read(16)
    assert h[:4] in (b'BIGF', b'BIG4'), path
    count, hdr = struct.unpack('>II', h[8:16])
    f.seek(16); ents = []
    for _ in range(count):
        off, size = struct.unpack('>II', f.read(8)); name = b''
        while (c := f.read(1)) != b'\0': name += c
        ents.append((name, off, size))
    return f, ents
def write(path, f, ents):
    hdr = 16 + sum(8 + len(n) + 1 for n, _, _ in ents) + 8  # + "L253\0\0\0\0"-style pad
    total = hdr + sum(s for _, _, s in ents)
    with open(path, 'wb') as o:
        o.write(b'BIGF' + struct.pack('<I', total) + struct.pack('>II', len(ents), hdr))
        off = hdr
        for n, _, s in ents:
            o.write(struct.pack('>II', off, s) + n + b'\0'); off += s
        o.write(b'L253\0\0\0\0')
        for _, o0, s in ents:
            f.seek(o0); o.write(f.read(s))
# BIGSPLIT_SKIP=a.big:b.big: leave out entries whose name is also in those archives (overridden anyway)
src, dstdir = sys.argv[1], sys.argv[2]
keep = int(sys.argv[3]) if len(sys.argv) > 3 else None
base = os.path.splitext(os.path.basename(src))[0]
f, ents = read(src)
skip = {n.lower() for p in filter(None, os.environ.get('BIGSPLIT_SKIP', '').split(':')) for n, _, _ in read(p)[1]}
ents = [e for e in ents if e[0].lower() not in skip]
# BIGSPLIT_KEEP=<file>: keep only the entries named in it (one per line, as CNC_FILE_LOG writes them)
if os.environ.get('BIGSPLIT_KEEP'):
    norm = lambda n: n.lower().replace('/', '\\')
    want = {norm(l.strip()) for l in open(os.environ['BIGSPLIT_KEEP'], encoding='latin-1') if l.strip()}
    ents = [e for e in ents if norm(e[0].decode('latin-1')) in want]
if keep is not None:
    write(os.path.join(dstdir, base + '.big'), f, ents[:keep]); sys.exit()
if os.path.getsize(src) <= LIMIT:
    write(os.path.join(dstdir, base + '.big'), f, ents); sys.exit()
parts, cur, sz = [], [], 0
for e in ents:
    if cur and sz + e[2] > LIMIT - (1 << 20): parts.append(cur); cur, sz = [], 0
    cur.append(e); sz += e[2]
parts.append(cur)
for i, p in enumerate(parts):
    write(os.path.join(dstdir, f'{base}_p{i+1:02d}.big'), f, p)
