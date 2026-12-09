"""Dec 7: the four heroes for the lobby's lab scene (bfgl.c lab_draw).

Reads characters_glb/<name>.glb (char2gltf.py) and bakes the idle animation Sc_w1_idle_general into posed frames (skinned on the
CPU here, so the viewer only blends two frames), with the textures decoded from the PNGs the .glb links to.

Usage: python lobby_chars.py "<Brute Force data folder>"   -> loader\\lobby\\char0..3.bin (0 Tex, 1 Brutus, 2 Hawk, 3 Flint)

File: 'BFL2', ntex, nprim, nv, nframes, fps (f32), height (f32)
      textures: w, h, RGBA rows (top first)      prims: tex, first index, index count
      ni, indices (u32)      uv: nv x 2 f32      frames: nframes x nv x (pos3 f32, normal 3 x s8 + pad)
The model stands on y = 0, centred on x/z, in metres, facing as exported (the viewer turns it)."""
import json, math, os, struct, sys, zlib

NAMES = ('tex', 'brutus', 'hawk', 'flint')
ANIM = 'Sc_w1_idle_general'
FPS = 10.0

def png_rgba(path):
    b = open(path, 'rb').read(); assert b[:8] == b'\x89PNG\r\n\x1a\n', path
    p = 8; idat = b''; pal = None; trns = None
    while p < len(b):
        n, t = struct.unpack('>I4s', b[p:p + 8]); d = b[p + 8:p + 8 + n]; p += 12 + n
        if t == b'IHDR': w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', d); assert bd == 8 and il == 0, (path, bd, il)
        elif t == b'PLTE': pal = d
        elif t == b'tRNS': trns = d
        elif t == b'IDAT': idat += d
        elif t == b'IEND': break
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ct]; raw = zlib.decompress(idat); st = w * ch
    out = bytearray(w * h * 4); prev = bytearray(st); q = 0
    for y in range(h):
        f = raw[q]; line = bytearray(raw[q + 1:q + 1 + st]); q += 1 + st
        for i in range(st):
            a = line[i - ch] if i >= ch else 0; c = prev[i - ch] if i >= ch else 0; up = prev[i]
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + up) & 255
            elif f == 3: line[i] = (line[i] + ((a + up) >> 1)) & 255
            elif f == 4:
                pp = a + up - c; pa, pb, pc = abs(pp - a), abs(pp - up), abs(pp - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else up if pb <= pc else c)) & 255
        prev = line
        for x in range(w):
            o = (y * w + x) * 4
            if ct == 6: out[o:o + 4] = line[x * 4:x * 4 + 4]
            elif ct == 2: out[o:o + 3] = line[x * 3:x * 3 + 3]; out[o + 3] = 255
            elif ct == 0: out[o:o + 3] = bytes([line[x]] * 3); out[o + 3] = 255
            elif ct == 4: out[o:o + 3] = bytes([line[x * 2]] * 3); out[o + 3] = line[x * 2 + 1]
            else:
                k = line[x]; out[o:o + 3] = pal[k * 3:k * 3 + 3]; out[o + 3] = trns[k] if trns and k < len(trns) else 255
    return w, h, bytes(out)

def qmat(q, t, s):
    x, y, z, w = q
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    return [[r[i][0] * s[0], r[i][1] * s[1], r[i][2] * s[2], t[i]] for i in range(3)] + [[0, 0, 0, 1]]

def mul(a, b): return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]

def slerp(a, b, f):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0: b = [-x for x in b]; d = -d
    if d > 0.9995: r = [x + (y - x) * f for x, y in zip(a, b)]
    else:
        th = math.acos(d); s = math.sin(th); r = [(x * math.sin((1 - f) * th) + y * math.sin(f * th)) / s for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in r)); return [x / n for x in r]

def bake(glb, out, hands_only=False, anim_name=None):   # anim_name: e.g. 'Sc_w2_idle_general' (the slot-2 gun's pose) -> char<k>_w2.bin
    ANIM_ = anim_name or ANIM
    b = open(glb, 'rb').read(); L = struct.unpack('<I', b[12:16])[0]; j = json.loads(b[20:20 + L])
    bp = 20 + L; BL = struct.unpack('<I', b[bp:bp + 4])[0]; bin_ = b[bp + 8:bp + 8 + BL]
    def acc(i):
        a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]; o = v.get('byteOffset', 0) + a.get('byteOffset', 0)
        n = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]; fmt = {5126: 'f', 5125: 'I', 5123: 'H', 5121: 'B'}[a['componentType']]
        sz = struct.calcsize(fmt); stride = v.get('byteStride', n * sz); res = []
        for k in range(a['count']): res.append(struct.unpack_from('<%d%s' % (n, fmt), bin_, o + k * stride))
        return res
    nodes = j['nodes']; parent = {}
    for i, nd in enumerate(nodes):
        for c in nd.get('children', []): parent[c] = i
    skin = j['skins'][0]; joints = skin['joints']; ibm = [[[m[c * 4 + r] for c in range(4)] for r in range(4)] for m in acc(skin['inverseBindMatrices'])]
    anim = next((a for a in j['animations'] if a['name'] == ANIM_), None)
    chans = []
    if anim:
        for c in anim['channels']:
            s = anim['samplers'][c['sampler']]; chans.append((c['target']['node'], c['target']['path'], [t[0] for t in acc(s['input'])], acc(s['output'])))
    dur = max((ch[2][-1] for ch in chans), default=0.0)
    nfr = max(1, int(dur * FPS)) if dur > 0 else 1
    mesh = j['meshes'][0]; texs, texkey, prims = [], {}, []
    pos, nrm, uv, jn, wt, idx = [], [], [], [], [], []
    gdir = os.path.dirname(glb)
    for pr in mesh['primitives']:
        a = pr['attributes']; base = len(pos)
        pos += acc(a['POSITION']); nrm += acc(a['NORMAL']); uv += acc(a['TEXCOORD_0']); jn += acc(a['JOINTS_0']); wt += acc(a['WEIGHTS_0'])
        ii = [t[0] + base for t in acc(pr['indices'])]
        ti = 0xFFFFFFFF
        m = j['materials'][pr['material']] if 'material' in pr else None
        bt = m and m.get('pbrMetallicRoughness', {}).get('baseColorTexture')
        if bt:
            uri = j['images'][j['textures'][bt['index']]['source']]['uri']
            if uri not in texkey:
                p = os.path.normpath(os.path.join(gdir, uri))
                if os.path.exists(p): texkey[uri] = len(texs); texs.append(png_rgba(p))
            ti = texkey.get(uri, 0xFFFFFFFF)
        prims.append((ti, len(idx), len(ii))); idx += ii
    def rest(i):
        nd = nodes[i]
        if 'matrix' in nd: m = nd['matrix']; return [[m[c * 4 + r] for c in range(4)] for r in range(4)]
        return None
    frames = []; hands = []
    for f in range(nfr):
        t = f / FPS; T = {}
        for i, nd in enumerate(nodes): T[i] = [list(nd.get('translation', (0, 0, 0))), list(nd.get('rotation', (0, 0, 0, 1))), list(nd.get('scale', (1, 1, 1)))]
        for node, path, times, vals in chans:
            k = 0
            while k + 1 < len(times) and times[k + 1] <= t: k += 1
            if k + 1 < len(times) and times[k + 1] > times[k]: fr = max(0.0, min(1.0, (t - times[k]) / (times[k + 1] - times[k]))); v0, v1 = vals[k], vals[k + 1]
            else: fr = 0.0; v0 = v1 = vals[k]
            slot = {'translation': 0, 'rotation': 1, 'scale': 2}[path]
            T[node][slot] = slerp(v0, v1, fr) if slot == 1 else [x + (y - x) * fr for x, y in zip(v0, v1)]
        G = {}
        def glob(i):
            if i in G: return G[i]
            r = rest(i); m = r if r is not None else qmat(T[i][1], T[i][0], T[i][2])
            G[i] = mul(glob(parent[i]), m) if i in parent else m; return G[i]
        JM = [mul(glob(n), ibm[k]) for k, n in enumerate(joints)]
        def palm(nm):   # a point in the palm: 7 cm along the hand bone toward the fingers (they lie at -x)
            i = [k for k, nd in enumerate(nodes) if nd.get('name') == nm][0]; M = glob(i)
            return [M[r][0] * -0.07 + M[r][3] for r in range(3)]
        hb = [k for k, nd in enumerate(nodes) if nd.get('name') == 'Bip01 R Hand'][0]
        lb = [k for k, nd in enumerate(nodes) if nd.get('name') == 'Bip01 L Hand'][0]
        hands.append(([row[:] for row in glob(hb)[:3]], [glob(lb)[r][0] * -0.07 + glob(lb)[r][3] for r in range(3)]))   # right hand's matrix (3 x 4), left palm
        fp = []
        if hands_only and f > 0: frames.append(None); continue
        for v in range(len(pos)):
            p, n = pos[v], nrm[v]; P = [0.0, 0.0, 0.0]; N = [0.0, 0.0, 0.0]; ws = wt[v]; sw = sum(ws) or 1.0
            for k in range(4):
                w = ws[k] / sw
                if w <= 0: continue
                M = JM[jn[v][k]]
                for r in range(3):
                    P[r] += w * (M[r][0] * p[0] + M[r][1] * p[1] + M[r][2] * p[2] + M[r][3])
                    N[r] += w * (M[r][0] * n[0] + M[r][1] * n[1] + M[r][2] * n[2])
            l = math.sqrt(sum(x * x for x in N)) or 1.0
            fp.append((P, [x / l for x in N]))
        frames.append(fp)
    xs = [p[0] for p, _ in frames[0]]; ys = [p[1] for p, _ in frames[0]]; zs = [p[2] for p, _ in frames[0]]
    cx, cz, y0 = (min(xs) + max(xs)) / 2, (min(zs) + max(zs)) / 2, min(ys); height = max(ys) - y0
    # Dec 8: where the gun goes: the right hand's matrix per frame and the hand part's attach point (objects-common.xml: the hero's model
    # archetype -> part 'Bip01 R Hand' -> its hardpoint; point + orientation w x y z), mirrored in z like everything else here
    import re
    D = os.path.dirname(os.path.dirname(glb)); ot = open(os.path.join(D, 'common', 'objecttypes-common.xml'), encoding='latin-1').read()
    ob = open(os.path.join(D, 'common', 'objects-common.xml'), encoding='latin-1').read(); hero = os.path.splitext(os.path.basename(glb))[0]
    i = ot.find('<name>%s</name>' % hero); mesh = re.search(r'<mesh-name>(#[0-9a-f]{8})', ot[i:i + 5000]).group(1)
    m = re.search(r'<archetype>\s*<name>%s</name>' % mesh, ob); seg = ob[m.start():ob.find('</archetype>', m.start())]
    an = dict(re.findall(r'<part-name>([^<]*)</part-name>\s*<archetype-name>([^<]*)</archetype-name>', seg))['Bip01 R Hand']
    m = re.search(r'<archetype>\s*<name>%s</name>' % an, ob); seg = ob[m.start():ob.find('</archetype>', m.start())]
    hp = re.search(r'<hardpoint>.*?<point>([^<]*)</point>\s*<ORIENTATION>([^<]*)', seg, re.S)
    pt = [float(v) for v in hp.group(1).split()]; q = [float(v) for v in hp.group(2).split()]
    att = struct.pack('<7f', pt[0], pt[1], -pt[2], q[0], -q[1], -q[2], q[3])
    hout = out.replace('.bin', '_hand.bin')
    open(hout, 'wb').write(b'BFH2' + struct.pack('<I', len(hands)) + att + b''.join(struct.pack('<15f', *([M[r][c] - ((cx, y0, cz)[r] if c == 3 else 0) for r in range(3) for c in range(4)] + [Lp[0] - cx, Lp[1] - y0, Lp[2] - cz])) for M, Lp in hands))
    print('%s: %d frames, attach point %s %s' % (os.path.basename(hout), len(hands), pt, q))
    if hands_only: return
    o = [b'BFL2', struct.pack('<IIIIff', len(texs), len(prims), len(pos), len(frames), FPS, height)]
    for w, h, px in texs: o += [struct.pack('<II', w, h), px]
    for p in prims: o.append(struct.pack('<III', *p))
    o.append(struct.pack('<I', len(idx))); o.append(struct.pack('<%dI' % len(idx), *idx))
    o.append(b''.join(struct.pack('<ff', u[0], u[1]) for u in uv))
    for fp in frames: o.append(b''.join(struct.pack('<3f4b', P[0] - cx, P[1] - y0, P[2] - cz, *[max(-127, min(127, int(round(x * 127)))) for x in N], 0) for P, N in fp))
    open(out, 'wb').write(b''.join(o))
    print('%s: %d vertices, %d triangles, %d textures, %d frames (%s %.2f s), height %.2f m, %d KB' % (os.path.basename(out), len(pos), len(idx) // 3, len(texs), len(frames),
          ANIM_ if anim else 'no animation', dur, height, os.path.getsize(out) // 1024))

if __name__ == '__main__':
    src = os.path.join(sys.argv[1], 'characters_glb'); dst = sys.argv[sys.argv.index('--out') + 1] if '--out' in sys.argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'loader', 'lobby')   # --out: the installer's lobby folder
    os.makedirs(dst, exist_ok=True)
    for k, n in enumerate(NAMES):
        bake(os.path.join(src, n + '.glb'), os.path.join(dst, 'char%d.bin' % k), '--hands' in sys.argv)
        bake(os.path.join(src, n + '.glb'), os.path.join(dst, 'char%d_w2.bin' % k), '--hands' in sys.argv, 'Sc_w2_idle_general')   # Dec 8: the slot-2 gun's idle
