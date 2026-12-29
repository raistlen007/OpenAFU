# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the small glass dome that hangs in space at the start of the film finale2, from scratch. Needs numpy, scipy and Pillow.
# By Scavanger (https://github.com/Scavanger).
#
#   python build_glass_capsule.py <out cinematic.glb>
#
# It is the dome of the next shot (build_glass_dome.py) seen from afar: the same floor, collar, clouds and glass with smaller and darker
# pictures, and below it a thin stem with a small yellow-green lamp at its end. Metres. The dome is 4 m wide and stands at the origin;
# it is made for a viewer at -z, who has -x on the right and looks down on it as in the next shot.
import sys
import numpy as np
from build_glass_dome import R, SIDE, UP, Set, add_clouds, add_glass, add_set
from build_spacedock import ellipsoid

SMALLER, DIM = 4, .75
TURN = np.diag([-1., 1., -1.]) * 2 / R  # from the axes of the big dome


class Small(Set):
    def mesh(self, name, parts):
        super().mesh(name, [(np.asarray(t) @ TURN, u, k) for t, u, k in parts])


def tube(a, b, r, steps=8):  # a rod from a to b
    a, b = np.array(a, float), np.array(b, float)
    way = (b - a) / np.linalg.norm(b - a)
    side = np.cross(way, (0, 0, 1) if abs(way[2]) < .9 else (1, 0, 0))
    side /= np.linalg.norm(side)
    t = np.linspace(0, 2 * np.pi, steps + 1)[:, None]
    ring = r * (np.cos(t) * side + np.sin(t) * np.cross(way, side))
    p, q = a + ring, b + ring
    return np.concatenate([np.stack([p[:-1], p[1:], q[1:]], 1), np.stack([p[:-1], q[1:], q[:-1]], 1)])


def capsule(out):
    m = Small()
    add_set(m, SMALLER, DIM, False); add_clouds(m, SMALLER, DIM); add_glass(m, SMALLER, DIM)
    metal = m.plain('Lattice', (.030, .060, .066), rough=.7)
    lamp = m.plain('EM_Lamp', (.10, .15, .03), (.16, .30, .03), 'Windows_Lamp')
    # the stem: four rods with rungs, tapering to the lamp; y is the way up from its foot
    foot = lambda k, y: (np.array([(1, 1), (1, -1), (-1, -1), (-1, 1)][k % 4]) * (.26 + .03 * (y + 5.2))).tolist()
    at = lambda k, y: (foot(k, y)[0], y, foot(k, y)[1])
    levels, rods = np.linspace(-.5, -5.1, 11), []
    for k in range(4):
        rods.append(tube(at(k, levels[0]), at(k, levels[-1]), .045))
        for i, y in enumerate(levels):
            rods.append(tube(at(k, y), at(k + 1, y), .030, 6))
            if i + 1 < len(levels):
                rods.append(tube(at(k + i % 2, y), at(k + 1 - i % 2, levels[i + 1]), .022, 6))
    rods.append(ellipsoid(0, -.98, 0, 1.45, .36, 32))  # the shell below the floor
    upright = np.stack([SIDE, UP, np.cross(SIDE, UP)])
    m.mesh('Stem', [(t @ upright, np.zeros((*t.shape[:2], 2)), k) for t, k in ((np.concatenate(rods), metal), (ellipsoid(0, -5.3, 0, .22, .22, 20), lamp))])
    m.save(out, 'Glass-Capsule', 'Made for OpenAFU', 'build_glass_capsule.py')


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('python build_glass_capsule.py <out.glb>')
    capsule(sys.argv[1])
