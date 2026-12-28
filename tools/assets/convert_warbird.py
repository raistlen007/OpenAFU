# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the Garidian warbird from the "Romulan Warbird" by Crusty Bread (Sketchfab, CC BY 4.0). Needs numpy, scipy and Pillow.
#
#   python convert_warbird.py <romulan warbird.obj> <textures folder> <out cinematic.glb>
#
# Geometry and UV map stay as they are; the ship is scaled to the length of the game's own model and moved to its
# pivot. The green paint gives way to the Garidian colours of the original films: beige hull, wine-red crest and
# beak, turquoise engines. As the map is shared by both sides, the paint is chosen by the place on the ship.
import io, json, struct, sys
import numpy as np
from PIL import Image
from scipy import ndimage as nd

SIZE = 4096
LENGTH = 1094.6                      # the original GARIDIAN.3DV in metres
CENTRE_Y, CENTRE_Z = -1.0, -10.4     # the middle of its bounds, seen from its pivot


def read_obj(path):
    v, t, n, faces = [], [], [], []
    for line in open(path, encoding='utf-8'):
        w = line.split()
        if not w:
            continue
        if w[0] == 'v':
            v.append([float(x) for x in w[1:4]])
        elif w[0] == 'vt':
            t.append([float(x) for x in w[1:3]])
        elif w[0] == 'vn':
            n.append([float(x) for x in w[1:4]])
        elif w[0] == 'f':
            c = [[int(i) - 1 for i in x.split('/')] for x in w[1:]]
            faces += [[c[0], c[i], c[i + 1]] for i in range(1, len(c) - 1)]
    f = np.array(faces)
    uv = np.array(t)[f[..., 1]]
    uv[..., 1] = 1 - uv[..., 1]
    return np.array(v)[f[..., 0]], uv, np.array(n)[f[..., 2]]


def place_map(p, uv):  # where on the ship each point of the map lies
    at = np.zeros((SIZE, SIZE, 3), np.float32)
    known = np.zeros((SIZE, SIZE), bool)
    for tri, q in zip(p, uv * SIZE - .5):
        x0, y0 = np.maximum(np.floor(q.min(0)).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(q.max(0)).astype(int) + 1, SIZE)
        a, b, c = q
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(area) < 1e-9 or x1 <= x0 or y1 <= y0:
            continue
        y, x = np.mgrid[y0:y1, x0:x1]
        u = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / area
        v = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / area
        m = (u >= -.02) & (v >= -.02) & (u + v <= 1.02)
        at[y0:y1, x0:x1][m] = (tri[0] + u[m][:, None] * (tri[1] - tri[0]) + v[m][:, None] * (tri[2] - tri[0]))
        known[y0:y1, x0:x1] |= m
    far, i = nd.distance_transform_edt(~known, return_indices=True)  # a margin, so that mipmaps do not bleed
    return at[i[0], i[1]], known, far < 12


def soft(v, width):  # 0..1 across an edge
    return np.clip(v / width + .5, 0, 1)


def main():
    if len(sys.argv) != 4:
        sys.exit('python convert_warbird.py <obj> <textures folder> <out.glb>')
    p, uv, n = read_obj(sys.argv[1])
    v = p.reshape(-1, 3)
    lo, hi = v.min(0), v.max(0)
    scale = LENGTH / (hi[2] - lo[2])
    p = (p - [0, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2]) * scale + [0, CENTRE_Y, CENTRE_Z]
    print('scale %.4f' % scale, p.reshape(-1, 3).min(0).round(1), p.reshape(-1, 3).max(0).round(1))

    def texture(name):
        im = Image.open('%s/warbird_%s.png' % (sys.argv[2], name)).convert('RGB')
        return np.array(im.resize((SIZE, SIZE), Image.LANCZOS) if im.size != (SIZE, SIZE) else im).astype(np.float32)

    paint, lamps, shine = texture('textures'), texture('lights'), texture('shader')
    at, known, _ = place_map(p, uv)
    x, y, z = np.abs(at[..., 0]), at[..., 1], at[..., 2]

    # paint: the old one's light and dark on new colours
    light = paint @ np.array([.3, .59, .11], np.float32)
    detail = np.clip(light / np.median(light[known]), .12, 1.5) ** 1.15
    beige, slate = np.array([142, 130, 112.]), np.array([70, 68, 66.])
    wine, teal = np.array([96, 29, 41.]), np.array([128, 138, 136.])
    head = z > 300
    crest = soft(17 - x, 1.2) * (z > 255) * soft(y + 175, 1)
    beak = soft(-112 + 1.62 * x - y, 1.5) * (z > 415)
    keel = soft(-122 - np.maximum(x - 80, 0) * .38 - y, 2) * (z > 20) * (z < 300) * soft(150 - x, 2)
    red = np.clip(np.maximum(np.maximum(crest, beak), keel), 0, 1)
    wing = soft(x - 95, 30) * ~head
    gap = soft(x - 215, 1.5) * soft(262 - x, 1.5) * (y > 45) * (z > 42)
    base = beige + (teal - beige) * wing[..., None] * .55
    base = base + (slate - base) * gap[..., None]
    base = base + (wine - base) * red[..., None]
    base = base * detail[..., None]

    # lamps: cabins almost white, engines turquoise, their front blue
    lit = lamps.max(2)
    green = nd.binary_dilation((lamps[..., 1] > 60) & (lamps[..., 1] > 1.6 * lamps[..., 0]), iterations=2)
    cabin = (lit > 40) & ~green
    # not everybody is at home: some two in five cabins are lit, in groups and unevenly, the others are dark panes
    rooms, count = nd.label(nd.binary_dilation(cabin, iterations=1))
    rng = np.random.default_rng(9)
    middle = np.array(nd.center_of_mass(cabin, rooms, np.arange(1, count + 1))).astype(int)
    crowd = nd.gaussian_filter(rng.random((SIZE // 16, SIZE // 16)), 2.2)[middle[:, 0] // 16, middle[:, 1] // 16]
    luck = rng.random(count) + (crowd - crowd.mean()) / crowd.std() * .28
    home = luck > np.quantile(luck, .58)
    tint = np.array([[255, 222, 170], [255, 238, 208], [226, 236, 255]])[rng.choice(3, count, p=[.55, .33, .12])]
    tint = np.concatenate([[[0, 0, 0]], tint * (rng.uniform(.45, 1, count) * home)[:, None]])
    print('cabins', count, 'lit', int(home.sum()))
    pane = np.array([26, 27, 30.])
    base = np.where(cabin[..., None], pane + tint[rooms] * .25, base)
    glow = np.where(cabin[..., None], np.clip(lit * 1.3 / 255, 0, 1)[..., None] * tint[rooms], 0)
    strength = (lamps[..., 1] / 255)[..., None]
    # the nacelle's inner side, which tracbloc shows close up. Its upper and lower halves share the map, so go by the
    # height from the middle, and close the dark seam there
    high = np.abs(y + 12)
    inner = (x > 340) & (x < 353.5)
    seam = inner & (high < 1.6) & (z > -109) & (z < 118.6)
    green |= seam
    strength[seam] = 1
    streak = (18 * np.cos(high * .95) + 12 * np.cos(high * 2.3 + 1))[..., None]
    grille = np.array([24, 214, 208.]) + streak * np.array([1.3, 1, 1])
    lines = np.maximum(soft(np.abs((z + 1000) % 15 - 7.5) - 7.1, .35), soft(.4 - np.abs(high - 11.2), .35))[..., None]
    grille += (np.array([42, 190, 128.]) - grille) * lines
    frame = (x > 340) & (x < 358) & (z > 155) & (z < 189) & (high < 13)
    green |= frame
    strength[frame] = 1
    green &= ~((x > 335) & (x < 362) & (z > 121) & (z < 153))  # stray lamps between the two
    front = np.array([12, 142, 235.])
    engine = np.where((z > 190)[..., None], front, np.where((x < 335)[..., None] | (z > 128)[..., None], front * .8, grille))
    engine = np.where(frame[..., None], np.array([84, 232, 150.]), engine)
    glow = np.where(green[..., None], engine * strength, glow)
    base = np.where(green[..., None], base * (1 - strength) + engine * .25 * strength, base)
    bars = (inner & ~green & (high < 13.5)) * np.maximum(soft(1 - np.abs(z - 146), .4), soft(1 - np.abs(z - 127), .4))
    base += (np.array([176, 206, 192.]) - base) * bars[..., None]
    glow += (np.array([52, 74, 65.]) - glow) * bars[..., None]

    # roughness in green, metal in blue
    s = shine.mean(2) / 255
    rough = np.stack([np.zeros_like(s), np.clip(.80 - .34 * s, 0, 1) * 255, np.full_like(s, 30)], -1)

    def picture(a, kind, size=SIZE, quality=90):
        im, out = Image.fromarray(a.clip(0, 255).astype('u1')), io.BytesIO()
        if size != SIZE:
            im = im.resize((size, size), Image.LANCZOS)
        im.save(out, kind, **({'quality': quality, 'subsampling': 0} if kind == 'JPEG' else {'optimize': True}))
        return out.getvalue(), 'image/' + kind.lower()

    pictures = [picture(base, 'JPEG'), picture(texture('normal'), 'JPEG', quality=93), picture(rough, 'JPEG', 2048), picture(glow, 'PNG')]

    # which triangles glow: by the lamps in their middle
    c = np.clip(uv.mean(1) * SIZE, 0, SIZE - 1).astype(int)
    on = green[c[:, 1], c[:, 0]]
    m = p.mean(1)
    side = np.where(m[:, 0] > 0, 'P', 'S')
    groups = {'Hull': ~on}
    for k in 'PS':
        groups['EM_Bussard_' + k] = on & (side == k) & (m[:, 2] > 190)
        groups['EM_Nacelle_' + k] = on & (side == k) & (m[:, 2] <= 190)

    blob, views, accessors, prims, materials = b'', [], [], [], []

    def store(data):
        nonlocal blob
        blob += b'\0' * (-len(blob) % 4)
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(data)})
        blob += data
        return len(views) - 1

    def accessor(a, kind, **more):
        accessors.append({'bufferView': store(a.tobytes()), 'componentType': 5126 if a.dtype == np.float32 else 5125,
                          'count': len(a), 'type': kind, **more})
        return len(accessors) - 1

    for name, pick in groups.items():
        if not pick.any():
            continue
        all_v = np.concatenate([p[pick], n[pick], uv[pick]], 2).reshape(-1, 8).astype(np.float32)
        one, index = np.unique(all_v, axis=0, return_inverse=True)
        a = {'POSITION': accessor(one[:, :3], 'VEC3', min=one[:, :3].min(0).tolist(), max=one[:, :3].max(0).tolist()),
             'NORMAL': accessor(one[:, 3:6], 'VEC3'), 'TEXCOORD_0': accessor(one[:, 6:], 'VEC2')}
        prims.append({'attributes': a, 'indices': accessor(index.ravel().astype(np.uint32), 'SCALAR'), 'material': len(materials)})
        material = {'name': name, 'doubleSided': True, 'normalTexture': {'index': 1}, 'emissiveTexture': {'index': 3}, 'emissiveFactor': [1, 1, 1],
                    'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicRoughnessTexture': {'index': 2}}}
        if name == 'Hull':
            material['extras'] = {'afu_emission': 'Windows_Hull'}
        materials.append(material)
        print(name, int(pick.sum()), 'triangles')
    images = [{'bufferView': store(d), 'mimeType': kind} for d, kind in pictures]
    print('pictures', [len(d) for d, _ in pictures])
    blob += b'\0' * (-len(blob) % 4)
    j = {'asset': {'version': '2.0', 'generator': 'OpenAFU tools/assets/convert_warbird.py',
                   'copyright': 'Romulan Warbird by Crusty Bread, CC BY 4.0; repainted for OpenAFU'},
         'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'name': 'Garidian-Warbird', 'children': [1]}, {'name': 'LOD0', 'mesh': 0}],
         'meshes': [{'name': 'Warbird', 'primitives': prims}], 'materials': materials, 'images': images,
         'textures': [{'source': i, 'sampler': 0} for i in range(4)],
         'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}],
         'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    s = json.dumps(j, separators=(',', ':')).encode()
    s += b' ' * (-len(s) % 4)
    with open(sys.argv[3], 'wb') as f:
        f.write(b'glTF' + struct.pack('<II', 2, 28 + len(s) + len(blob)) + struct.pack('<I', len(s)) + b'JSON' + s)
        f.write(struct.pack('<I', len(blob)) + b'BIN\0' + blob)


if __name__ == '__main__':
    main()
