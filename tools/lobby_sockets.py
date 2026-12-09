"""Dec 8: where each hero's right hand holds a gun, measured in the game (input.c grip_probe, log lines "[grip] Hero gun hand <12> gun <12> left <3>":
the right hand part (character +0x3FC) and the gun's first part (weapon +0x6C), rotation rows at +0x14 and position at +0x38, x1000).

The game places a gun so that its grip hardpoint (#10ab40ac, from lobby_weapons.py) sits in a fixed socket of the hand:
    gun = hand * socket * grip^-1      ->      socket = (hand^-1 * gun) * grip
(two different guns of Tex gave the same socket to 1 mm). Written mirrored in z like the other lobby files.

Usage: python lobby_sockets.py <bfloader.log with [grip] lines>   -> loader\\lobby\\sockets.bin
File: 'BFS1', then for Tex, Brutus, Hawk, Flint: long-gun socket, pistol socket; each rotation 3x3 (rows) + position 3 = 12 f32.
A hero without a measured pistol takes Flint's (Hawk shares her body size); one without a long gun takes its pistol socket."""
import os, re, struct, sys

NAMES = 'bio_pistol laser_pistol particle_pistol sonic_pistol standard_pistol kman_auto bio_rifle cutter_rifle energy_rifle grenade_rifle laser_rifle particle_rifle rail_rifle sonic_rifle standard_rifle standard_shotgun mk_aslt lshot_75 bio_cannon laser_cannon missile_cannon particle_cannon rail_cannon sonic_cannon standard_cannon pu_cutter therm_sweeper'.split()
HEROES = ['Tex', 'Brutus', 'Hawk', 'Flint']

def qm(w, x, y, z):
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
            [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]]
T = lambda m: [[m[j][i] for j in range(3)] for i in range(3)]
mm = lambda a, b: [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
mv = lambda a, v: [sum(a[i][k] * v[k] for k in range(3)) for i in range(3)]

def main(log):
    here = os.path.dirname(os.path.abspath(__file__)); lob = os.path.join(here, '..', 'loader', 'lobby')
    b = open(os.path.join(lob, 'weapons.bin'), 'rb').read(); n = struct.unpack_from('<I', b, 4)[0]; p = 8; grip = {}
    for i in range(n):
        nv, ni, tw, th = struct.unpack_from('<4I', b, p); g = struct.unpack_from('<8f', b, p + 16); p += 48 + tw * th * 4 + nv * 24 + ni * 4
        grip[NAMES[i]] = ((g[0], g[1], -g[2]), (g[4], -g[5], -g[6], g[7]))   # back to the game's own (unmirrored) space
    sock = {}
    for m in re.finditer(r'\[grip\] (\w+) (\w+) hand(.*?)gun(.*?)left', open(log, encoding='latin-1').read()):
        hero, gun = m.group(1), m.group(2)
        if hero not in HEROES or gun not in grip: continue
        h = [float(v) / 1000 for v in m.group(3).split()]; g = [float(v) / 1000 for v in m.group(4).split()]
        H = [h[0:3], h[3:6], h[6:9]]; G = [g[0:3], g[3:6], g[6:9]]
        R = mm(T(H), G); pr = mv(T(H), [g[9 + i] - h[9 + i] for i in range(3)])
        pg, q = grip[gun]; RX = mm(R, qm(*q)); px = [pr[i] + sum(R[i][k] * pg[k] for k in range(3)) for i in range(3)]
        cls = 'pistol' if NAMES.index(gun) < 6 else 'long'
        sock[(hero, cls)] = (RX, px); print('%-7s %-6s from %-16s pos %s' % (hero, cls, gun, [round(v, 3) for v in px]))
    out = [b'BFS1']
    for hero in HEROES:
        for cls in ('long', 'pistol'):
            s = sock.get((hero, cls)) or (sock.get(('Flint', 'pistol')) if cls == 'pistol' else None) or sock.get((hero, 'pistol' if cls == 'long' else 'long'))
            if not s: sys.exit('no %s socket for %s: play with that hero holding one' % (cls, hero))
            R, pp = s; S = [1, 1, -1]
            out.append(struct.pack('<12f', *[R[i][j] * S[i] * S[j] for i in range(3) for j in range(3)], pp[0], pp[1], -pp[2]))
    open(os.path.join(lob, 'sockets.bin'), 'wb').write(b''.join(out)); print('wrote sockets.bin')

if __name__ == '__main__':
    main(sys.argv[1])
