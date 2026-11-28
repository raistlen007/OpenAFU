# Independent Python readers for .img/.lbm/.mtl-family/model files -> textures.tsv golden hashes.
# Usage: make_golden_textures.py <game dir> <golden dir>   (needs Pillow for .img)
import sys, struct, hashlib
from pathlib import Path
from PIL import Image
game, out = Path(sys.argv[1]), Path(sys.argv[2])
rows = []
def H(*bs):
    h = hashlib.sha256()
    for b in bs: h.update(bytes(b))
    return h.hexdigest()
def cstr(b): return b.split(b'\0')[0].decode('latin1')
for p in sorted(game.iterdir()):
    n, ext = p.name.lower(), p.suffix.lower()
    if ext == '.img':
        im = Image.open(p, 'r', ('GIF',))
        pal = (im.getpalette() or [])
        pal = pal[:len(pal)]
        rows.append(f'{n}\t0\t{im.width}x{im.height}\t{H(im.tobytes())}')
    elif ext == '.lbm':
        d = p.read_bytes(); o = 12; comp = False; w = h = 0; body = bytearray(); cmap = bytearray()
        while o + 8 <= len(d):
            t = d[o:o+4]; sz, = struct.unpack_from('>I', d, o + 4); c = d[o+8:o+8+sz]; o += 8 + sz
            if t == b'BMHD': w, h = struct.unpack_from('>HH', c, 0); comp = c[10] == 1
            elif t == b'CMAP': cmap = bytearray(c[:len(c)//3*3])
            elif t == b'BODY':
                if comp:
                    i = 0
                    while i < len(c):
                        k = c[i]; i += 1
                        if k < 128: body += c[i:i+k+1]; i += k + 1
                        elif k > 128: body += bytes([c[i]]) * (257 - k); i += 1
                else: body = bytearray(c)
        assert len(body) == w * h, p
        rows.append(f'{n}\t0\t{w}x{h}\t{H(body)}')
        rows.append(f'{n}\t1\tcmap\t{H(cmap)}')
    elif ext in ('.mtl', '.mtr', '.dmg'):
        d = p.read_bytes(); cnt, = struct.unpack_from('<I', d, 4); lines = []
        for i in range(cnt):
            b = 0x1e + 36 * i; t, = struct.unpack_from('<I', d, b + 8)
            lines.append(f'{t}|{cstr(d[b+16:b+29])}|{cstr(d[b+29:b+36])}')
        joined = "\n".join(lines).encode()
        rows.append(f'{n}\t0\t{cnt}\t{H(joined)}')
    elif ext in ('.3dv', '.3dr') or ext.startswith('.pc') and ext[3:].isdigit():
        d = p.read_bytes(); B = 0x1e
        nmesh, moff = struct.unpack_from('<II', d, B + 4)
        for i in range(nmesh):
            q = B + moff + 44 * i
            nv, nf, two, vo, uo, z1, z2, fo, vno, fno, fdo = struct.unpack_from('<iIIIIIIIIII', d, q)
            nv = abs(nv); parts = [d[B+vo:B+vo+nv*12]]
            if uo: parts.append(d[B+uo:B+uo+nv*8])
            if fo: parts.append(d[B+fo:B+fo+nf*8])
            if vno: parts.append(d[B+vno:B+vno+nv*12])
            if fno: parts.append(d[B+fno:B+fno+nf*12])
            if fdo: parts.append(d[B+fdo:B+fdo+nf*4])
            rows.append(f'{n}\t{i}\t{nv}v{nf}f\t{H(*parts)}')
(out / 'textures.tsv').write_text('\n'.join(rows) + '\n')
print(len(rows), 'rows')
