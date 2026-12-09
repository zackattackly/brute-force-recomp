"""Dec 8: the 27 player weapons' models for the lobby's lab scene (bfgl.c lab_draw shows the hero's chosen primary in the right hand).

Usage: python lobby_weapons.py "<Brute Force data folder>"   -> loader\\lobby\\weapons.bin

Each weapon's object type (objecttypes-*.xml) names its mesh (<mesh-name>); the mesh comes from the level mesh libraries
(objects-*.xml + .ivd, read with mesh2obj.py), z mirrored like char2gltf.py so it matches the baked characters.
File: 'BFW1', count, then per weapon (order of input.c g_wpn_name): nv, ni, tex w, tex h, grip point 3 f32, barrel direction along z (+1 / -1), grip orientation w x y z, RGBA (w*h*4),
      vertices nv x (pos3 f32, normal 3 x s8 + pad, uv2 f32) = 24 bytes, indices ni x u32.   nv = 0: not found."""
import glob, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mesh2obj as MO
from lobby_chars import png_rgba

WEAPONS = [('bio_pistol', 'bio_pistol'), ('laser_pistol', 'laser_pistol'), ('particle_pistol', 'particle_pistol'), ('sonic_pistol', 'sonic_pistol'),
           ('standard_pistol', 'standard_pistol'), ('kman_auto', '#eae7f2e3'),
           ('bio_rifle', 'bio_rifle'), ('cutter_rifle', 'cutter_rifle'), ('energy_rifle', 'energy_rifle'), ('grenade_rifle', 'grenade_rifle'),
           ('laser_rifle', 'laser_rifle'), ('particle_rifle', 'particle_rifle'), ('rail_rifle', 'rail_rifle'), ('sonic_rifle', 'sonic_rifle'),
           ('standard_rifle', 'standard_rifle'), ('standard_shotgun', 'standard_shotgun'), ('mk_aslt', '#0c3db625'), ('lshot_75', '#f14691fc'),
           ('bio_cannon', 'bio_cannon'), ('laser_cannon', 'laser_cannon'), ('missile_cannon', 'missile_cannon'), ('particle_cannon', 'particle_cannon'),
           ('rail_cannon', 'rail_cannon'), ('sonic_cannon', 'sonic_cannon'), ('standard_cannon', 'standard_cannon'), ('pu_cutter', '#160ad066'),
           ('therm_sweeper', '#0781db47')]

def main(root, dst=None):
    otypes = glob.glob(os.path.join(root, '*', 'objecttypes-*.xml'))
    texts = {f: open(f, encoding='latin-1').read() for f in otypes}
    libs = glob.glob(os.path.join(root, '*', 'objects-*.xml'))
    libtext = {f: open(f, encoding='latin-1').read() for f in libs}
    mats, pngs = MO.index_data(root)
    out = [b'BFW1', struct.pack('<I', len(WEAPONS))]
    for nick, tname in WEAPONS:
        mesh = None; fire = '#ecc0aa78'
        for f, t in texts.items():
            i = t.find('<name>%s</name>' % tname)
            while i >= 0 and not any(w in t[i:i + 200] for w in ('<object-type>OT_WEAPON</object-type>', '<object-type>20</object-type>')): i = t.find('<name>%s</name>' % tname, i + 1)   # 20 = OT_WEAPON without enums.json (make_lobby.py)
            if i < 0: continue
            m = re.search(r'<mesh-name>(#[0-9a-f]{8})</mesh-name>', t[i:i + 4000])
            fh = re.search(r'<fire-hardpoint-name>(#[0-9a-f]{8})</fire-hardpoint-name>', t[i:i + 30000])
            if m: mesh = m.group(1); fire = fh.group(1) if fh else '#ecc0aa78'; break
        grip = None; meshes = []; hps = {}; gq = [1.0, 0.0, 0.0, 0.0]
        def arch(name, depth=0):   # an archetype: its first <mesh-name> (highest LOD), hardpoint #10ab40ac = the grip; <parts> = pieces joined at the origin
            nonlocal grip
            for f, t in libtext.items():
                m0 = re.search(r'<archetype>\s*<name>%s</name>' % name, t); i = m0.start() if m0 else -1
                if i < 0: continue
                seg = t[i:t.find('</archetype>', i)]
                g = re.search(r'<name>#10ab40ac</name>.*?<point>([^<]*)</point>\s*<ORIENTATION>([^<]*)', seg, re.S)
                if g and grip is None: grip = [float(v) for v in g.group(1).split()]; gq[:] = [float(v) for v in g.group(2).split()]
                for hn, hpnt in re.findall(r'<hardpoint>\s*<name>(#[0-9a-f]{8})</name>.*?<point>([^<]*)</point>', seg, re.S): hps.setdefault(hn, [float(v) for v in hpnt.split()])
                parts = re.findall(r'<archetype-name>(#[0-9a-f]{8})</archetype-name>', seg)
                if parts and depth < 3:
                    for q in parts: arch(q, depth + 1)
                    return
                m = re.search(r'<mesh-name>(#[0-9a-f]{8})</mesh-name>', seg)
                if m: meshes.append(m.group(1))
                return
        if mesh: arch(mesh)
        verts, tris, tex = [], [], None
        for mn in meshes:
            for f, t in libtext.items():
                if '<name>%s</name>' % mn not in t: continue
                lib, data = MO.load_library(f)
                if lib is None: continue
                done = False
                for me in lib.iter('mesh'):
                    nm = me.find('name')
                    if nm is None or (nm.text or '').strip() != mn: continue
                    idx = {'meshes': 0, 'skipped': 0, 'terrain': 0}
                    for oname, mat, vv, tt, terr in MO.mesh_geometry(me, data, {}, idx):
                        base = len(verts); verts += vv; tris += [(a + base, c + base, b + base) for a, b, c in tt]
                        if tex is None and mat:
                            p = MO.texture_png(mat, mats, pngs)
                            if p: tex = png_rgba(p)
                    done = True; break
                if done: break
        geo = (verts, tris, tex) if verts else None
        if not geo or not geo[0]:
            print('%-16s %s: not found' % (nick, mesh)); out.append(struct.pack('<IIII8f', 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0)); continue
        verts, tris, tex = geo
        tw, th, px = tex if tex else (0, 0, b'')
        gp = grip or [0.0, 0.0, 0.0]; mz = hps.get(fire)
        fwd = (1.0 if -mz[2] > -gp[2] else -1.0) if mz else 1.0   # the barrel points along +z or -z (our mirrored z)
        print('   grip', gp, 'muzzle', fire, mz, 'forward', fwd)
        out.append(struct.pack('<IIII8f', len(verts), len(tris) * 3, tw, th, gp[0], gp[1], -gp[2], fwd, gq[0], -gq[1], -gq[2], gq[3])); out.append(px)
        for (x, y, z), (nx, ny, nz), uv in verts:
            n = [max(-127, min(127, int(round(v * 127)))) for v in (nx, ny, -nz)]
            out.append(struct.pack('<3f4b2f', x, y, -z, n[0], n[1], n[2], 0, *(uv if uv else (0.0, 0.0))))
        out.append(struct.pack('<%dI' % (len(tris) * 3), *[k for t in tris for k in t]))
        xs = [v[0][0] for v in verts]; ys = [v[0][1] for v in verts]; zs = [-v[0][2] for v in verts]
        print('%-16s %s: %d vertices, %d triangles, texture %dx%d, box x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f' % (nick, mesh, len(verts), len(tris), tw, th,
              min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)))
    dst = dst or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'loader', 'lobby', 'weapons.bin')
    open(dst, 'wb').write(b''.join(out)); print('wrote', dst, os.path.getsize(dst) // 1024, 'KB')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)   # optional output file (the installer's lobby\weapons.bin)
