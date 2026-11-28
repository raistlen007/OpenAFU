# Independent (Python) reader for .mrg / cursor.dat / .fon producing golden hashes: bitmaps.tsv
# Usage: make_golden_bitmaps.py <game dir> <golden dir>
import sys, struct, hashlib
from pathlib import Path
game, out = Path(sys.argv[1]), Path(sys.argv[2])
rows = []
def H(b): return hashlib.sha256(bytes(b)).hexdigest()
for p in sorted(game.iterdir()):
    n, d = p.name.lower(), None
    if p.suffix.lower() == '.mrg':
        d = p.read_bytes(); cnt, = struct.unpack_from('<H', d, 0)
        offs = struct.unpack_from('<%dI' % cnt, d, 2); eof, = struct.unpack_from('<I', d, 2 + 4 * cnt)
        assert eof == len(d), p
        for i, o in enumerate(offs):
            w, h = struct.unpack_from('<HH', d, o); rows.append(f'{n}\t{i}\t{w}x{h}\t{H(d[o+4:o+4+w*h])}')
    elif n == 'cursor.dat':
        d = p.read_bytes(); o = 0; i = 0
        while o < len(d):
            w, h = struct.unpack_from('<HH', d, o); rows.append(f'{n}\t{i}\t{w}x{h}\t{H(d[o+4:o+4+w*h])}'); o += 4 + w * h; i += 1
        assert o == len(d)
    elif p.suffix.lower() == '.fon':
        d = p.read_bytes(); _, hgt, st, en, size, _, typ, dw = struct.unpack_from('<BBBBHBBB', d, 0); o = 9
        for c in range(st, en + 1):
            if o >= len(d): break
            cw = d[o]; o += 1
            if typ == 0:
                if o + hgt > len(d): break
                px = bytearray()
                for y in range(hgt):
                    for x in range(cw): px.append(1 if d[o + y] & (0x80 >> x) else 0)
                o += hgt
            else:
                if cw == 0xFF: cw = dw
                if o + hgt * dw > len(d): break
                px = bytearray()
                for y in range(hgt):
                    px += d[o + y * dw: o + y * dw + cw]
                o += hgt * dw
            rows.append(f'{n}\t{c}\t{cw}x{hgt}\t{H(px)}')
(out / 'bitmaps.tsv').write_text('\n'.join(rows) + '\n')
print(len(rows), 'rows')
