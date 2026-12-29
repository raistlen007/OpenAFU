# SPDX-License-Identifier: GPL-3.0-or-later
# By Scavanger.
# Puts the view into the bridge on the Chodak dreadnought's display, for the shots from outside. Needs numpy and Pillow.
#
#   python paint_chodak_window.py <Chodak-Dreadnought/cinematic.glb> <picture of Chodak-Bridge seen through its window>
#
# The picture is one of our own model, taken head on from just outside the glass with the window's frame cut off.
import io
import json
import struct
import sys
import numpy as np
from PIL import Image, ImageFilter

PLACE = (.3657, .1700, .5843, .5050)  # the window on the display's map: left, top, right, bottom
CLEAR = (.3590, .1560, .5925, .5830)  # what is dark around it
LIGHT = .48


def main(path, view):
    b = open(path, 'rb').read()
    n = struct.unpack('<I', b[12:16])[0]
    j, blob = json.loads(b[20:20 + n]), b[28 + n:]
    parts = [blob[v.get('byteOffset', 0):][:v['byteLength']] for v in j['bufferViews']]
    material = next(m for m in j['materials'] if m['name'] == 'EM_Bridge')
    im = j['images'][j['textures'][material['emissiveTexture']['index']]['source']]
    display = Image.open(io.BytesIO(parts[im['bufferView']])).convert('RGB')
    w, h = display.size
    print('display', w, h)

    def at(p):
        return [round(p[0] * w), round(p[1] * h), round(p[2] * w), round(p[3] * h)]

    display.paste((0, 0, 0), at(CLEAR))
    x0, y0, x1, y1 = at(PLACE)
    edge = max(w // 700, 2)
    display.paste((70, 78, 80), (x0 - edge, y0 - edge, x1 + edge, y1 + edge))
    a = np.asarray(Image.open(view).convert('RGB').resize((x1 - x0, y1 - y0), Image.LANCZOS), np.float32) * LIGHT
    yy, xx = np.mgrid[0:1:a.shape[0] * 1j, 0:1:a.shape[1] * 1j]
    sheen = np.exp(-((xx + yy * .35 - .32) / .05) ** 2) * .5 + np.exp(-((xx + yy * .35 - .45) / .02) ** 2) * .35  # light on the glass
    a += (sheen * (1 - yy * .7))[..., None] * np.array((20, 26, 28))
    display.paste(Image.fromarray(a.clip(0, 255).astype('u1')).filter(ImageFilter.UnsharpMask(1.5, 60, 0)), (x0, y0))
    out = io.BytesIO()
    display.save(out, 'JPEG', quality=93, subsampling=0)
    parts[im['bufferView']], im['mimeType'] = out.getvalue(), 'image/jpeg'
    whole = []
    size = 0
    for v, p in zip(j['bufferViews'], parts):
        pad = -size % 4
        whole.append(b'\0' * pad + p)
        v['byteOffset'], v['byteLength'] = size + pad, len(p)
        size += pad + len(p)
    data = b''.join(whole) + b'\0' * (-size % 4)
    j['buffers'][0]['byteLength'] = len(data)
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(path, 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(data)) + struct.pack('<I', len(s)) + b'JSON' + s)
        f.write(struct.pack('<I', len(data)) + b'BIN\0' + data)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        sys.exit('python paint_chodak_window.py <cinematic.glb> <picture>')
    main(*sys.argv[1:])
