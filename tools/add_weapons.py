"""Gives every campaign chapter all 27 player weapons (Dec 15, user: "i tried to put the l shot on tex but it didnt change").

A chapter only brings the weapons its mission uses: EDIT CLASS's choice was dropped when the weapon was missing. This copies the missing ones from
another chapter of the player's own game: the weapon's object type and everything it needs (by name hash) that neither the chapter nor
"common" has: object types (shots, effects), archetypes, meshes, collision, materials, textures, sounds. New items go at the end of their list, new data at
the end of the data file, so nothing that was there moves (the vertex data follows the index data: the index part grows, vertex offsets count from its end).

  python add_weapons.py GAME_FOLDER OUT_FOLDER [chapter ...]

Writes OUT_FOLDER\\<chapter>.bfw, which the loader puts into the unpacked chapter when a mission loads (patch.c wpn_check). Made from the game: never distribute."""
import sys, os, struct, tarfile, re, glob, zlib, shutil
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
if not os.path.exists(os.path.join(HERE, 'names.json')): shutil.copyfile(os.path.join(HERE, 'lobby_names.json'), os.path.join(HERE, 'names.json'))   # as make_lobby.py
import xmb2xml, xmbedit
from bfhash import bfhash
from xmbedit import Tok, match_end

WEAPONS = [0xe671e0f8, 0x0a6efa4f, 0xf9d9c089, 0xfc8af8aa, 0xe93533d1, 0xeae7f2e3, 0x08ae4782, 0x1545a4e4, 0xea241276, 0xe9be70f0, 0x197bfb0e, 0x1c8e42e0, 0x054f7143, 0xfa1e9bc8,
           0xffee5e70, 0xfa9e169d, 0x0c3db625, 0xf14691fc, 0x096d03f6, 0xe5721941, 0xed3f6b0c, 0x16c52387, 0x1b0310e6, 0x13961ba4, 0x0629d0df, 0x160ad066, 0x0781db47]   # input.c g_wpn_hash
LIBS = ('objecttypes', 'objects', 'materials', 'textures', 'sounds')
KEY = {bfhash('name'), bfhash('id'), bfhash('file-name')}
H = lambda s: int(s, 16) if re.fullmatch('[0-9a-f]{8}', s) else bfhash(s)
u32 = lambda v: struct.unpack('<I', v)[0]

class Item:
    __slots__ = ('lst', 'key', 'toks')
class Lst:
    __slots__ = ('pos', 'parent', 'items', 'end', 'rep')   # rep: a count token stands at pos; a single item has none (pos = the parent's token)

class Lib:
    """one .xmb: its lists of named items (at most two levels down)"""
    def __init__(self, path, ch, b):
        self.doc = xmbedit.load(path); self.b = b; self.ch = ch; self.lists = []; self.by = {}; T = self.doc.toks; i = 0; st = []
        while i < len(T):
            k = T[i].w >> 12
            one = k == 0 and len(st) == 1 and b == 'objecttypes' and T[i + 1].w >> 12 == 0
            if k == 0: st.append(T[i].w & 0xfff)
            elif k == 0xc: st.pop()
            if one or k == 9 and len(st) <= 2:
                L = Lst(); L.pos = i; L.parent = tuple(st); L.items = []; L.rep = not one; i += 1
                for _ in range(1 if one else T[L.pos].w & 0xfff):
                    e = match_end(T, i) if T[i].w >> 12 == 0 else i
                    it = Item(); it.lst = L; it.toks = T[i:e + 1]; it.key = next((u32(t.v) for t in it.toks if t.w >> 12 == 0xa and len(t.v) == 4 and self.doc.names[t.w & 0xfff] in KEY), None); i = e + 1
                    L.items.append(it); self.by.setdefault((self.kind(L, it), it.key), it)
                L.end = i; self.lists.append(L); continue
            i += 1
    def kind(self, L, it): return (self.b, self.doc.names[L.parent[-1]] if self.b != 'objecttypes' else 0, self.doc.names[it.toks[0].w & 0xfff] if self.b != 'objecttypes' else 0)

def val(doc, toks, h):   # the first value of this field
    return next((t for t in toks if t.w >> 12 == 0xa and doc.names[t.w & 0xfff] == h), None)

F = {k: bfhash(k) if not k.startswith('_') else int(k[1:], 16) for k in ('data-file-size', 'data-size', 'offset', 'size', '_085e25da', '_fbb881da', '_0cdffa25', '_e9e44859', 'resource-type')}
CAMPAIGN = re.compile(r'(m\d\d_\w|e\d\d)$')

class Chapter:
    def __init__(self, game, name, tmp):
        self.n = name; self.dir = os.path.join(tmp, name); os.makedirs(self.dir, exist_ok=True); self.lib = {}; self.data = {}
        with tarfile.open(os.path.join(game, 'data', name + '.tgz')) as t:
            for m in t.getmembers():
                b = os.path.basename(m.name.replace('\\', '/'))
                if not m.isfile(): continue
                if b in [f'{l}-{name}.xmb' for l in LIBS]:
                    p = os.path.join(self.dir, b); open(p, 'wb').write(t.extractfile(m).read()); self.lib[b.split('-')[0]] = p
                elif b in (f'objects-{name}.ivd', f'objects-{name}.ipn', f'textures-{name}.tex', f'sounds-{name}.mem'): self.data[b.split('.')[-1]] = t.extractfile(m).read()
        self.lib = {l: Lib(p, name, l) for l, p in self.lib.items()}; self.keys = set()
        for L in self.lib.values(): self.keys |= {(k[0][0], k[0][1], k[1]) for k in L.by}
        self.of = {}
    def next_off(self, kind, o, end):   # where the block at this offset ends: the next different offset
        if kind not in self.of:
            T = self.lib['objects'].doc; f = {'ipn': '_e9e44859', 'idx': '_fbb881da', 'vtx': '_0cdffa25'}[kind]
            self.of[kind] = sorted({u32(t.v) for t in T.toks if t.w >> 12 == 0xa and T.names[t.w & 0xfff] == F[f]})
        return next((x for x in self.of[kind] if x > o), end)

def closure(src, dst, com, w):
    """the items this weapon needs that neither the chapter nor common has: {(lib, key): item}, or None (the source has no such weapon)"""
    ot = src.lib['objecttypes']; it = ot.by.get((('objecttypes', 0, 0), w)); res = []; seen = set()
    if not it: return None
    q = [('objecttypes', it)]; seen.add(id(it)); skip = []
    while q:
        b, it = q.pop(); L = src.lib[b]; res.append((b, it))
        hs = [u32(t.v) for t in it.toks if len(t.v) == 4 and t.w >> 12 == 0xa] + [struct.unpack_from('<I', t.v, i)[0] for t in it.toks if t.w >> 12 == 0xd for i in range(len(t.v) - 3)]   # 0xd: a list of values
        for h in hs:
            if not h: continue
            for c, M in src.lib.items():
                for k, j in M.index.get(h, ()):
                    if id(j) in seen: continue
                    if (k[0], k[1], h) in dst.keys or (k[0], k[1], h) in com.keys: continue
                    seen.add(id(j)); q.append((c, j))
    return res

def put(t, v): return Tok(t.w, struct.pack('<I', v))
def pad(b, n): b.extend(bytes(-len(b) % n))

def merge(dst, com, srcs, weapons, out):
    add = {l: [] for l in LIBS}; have = set(dst.keys); names = []; miss = []
    for w in weapons:
        if ('objecttypes', 0, w) in have: continue
        for s in srcs:
            if s is dst or ('objecttypes', 0, w) not in s.keys: continue
            c = closure(s, dst, com, w); break
        else: miss.append(w); continue
        for b, it in c:
            k = s.lib[b].kind(it.lst, it); key = (k[0], k[1], it.key)
            if key not in have: have.add(key); add[b].append((s, it, k))
        names.append(w)
    if not names: return None
    # ---- the data files
    D = {k: bytearray() for k in ('idx', 'vtx', 'ipn', 'tex', 'mem')}; base = {k: len(v) for k, v in dst.data.items()}; O = dst.lib['objects'].doc
    isz = u32(val(O, O.toks, F['_085e25da']).v); vis = {}
    def blk(s, kind, o, data, end, al):
        if (s.n, kind, o, end) not in vis: pad(D[kind], al); vis[s.n, kind, o, end] = len(D[kind]); D[kind].extend(data[o:end])
        return vis[s.n, kind, o, end]
    new = {l: [] for l in LIBS}; drop = set()
    for s, it, k in add['sounds']:   # only waves that lie in the chapter's memory bank: a streamed one is in the chapter's .xwb
        d = s.lib['sounds'].doc
        rt = val(d, it.toks, F['resource-type'])
        if rt is not None and rt.v != b'\x01': drop.add(it.key)   # 1 = SRT_MEMORY
    for b in LIBS:
        for s, it, k in add[b]:
            d = s.lib[b].doc; T = [Tok(t.w, t.v) for t in it.toks]; nm = [d.names[t.w & 0xfff] if t.w >> 12 == 0xa else 0 for t in T]
            if b == 'sounds' and (it.key in drop or any(len(t.v) == 4 and u32(t.v) in drop for t in T)): continue
            if b == 'objects':
                sx = u32(val(d, d.toks, F['_085e25da']).v)
                for i, n in enumerate(nm):
                    o = u32(T[i].v) if len(T[i].v) == 4 else 0
                    if n == F['_e9e44859']: T[i] = put(T[i], (base['ipn'] + 15 & ~15) + blk(s, 'ipn', o, s.data['ipn'], s.next_off('ipn', o, len(s.data['ipn'])), 16))
                    elif n == F['_fbb881da']: T[i] = put(T[i], isz + blk(s, 'idx', o, s.data['ivd'], s.next_off('idx', o, sx), 8))
                    elif n == F['_0cdffa25']: T[i] = put(T[i], base['ivd'] + blk(s, 'vtx', o, s.data['ivd'], s.next_off('vtx', o, len(s.data['ivd'])), 8))   # + the index part's growth, below
            elif b == 'textures':
                i, j = nm.index(F['offset']), nm.index(F['size']); o = u32(T[i].v); T[i] = put(T[i], (base['tex'] + 127 & ~127) + blk(s, 'tex', o, s.data['tex'], o + u32(T[j].v), 128))
            elif b == 'sounds' and F['offset'] in nm:
                i, j = nm.index(F['offset']), nm.index(F['size']); o = u32(T[i].v); T[i] = put(T[i], base['mem'] + blk(s, 'mem', o, s.data['mem'], o + u32(T[j].v), 36))
            new[b].append((k, it.key, T, s.lib[b].doc.names[it.lst.parent[-1]]))
    pad(D['idx'], 32); pad(D['vtx'], 32); pad(D['tex'], 128); pad(D['ipn'], 16); assert base['mem'] % 36 == 0; grow = len(D['idx'])
    os.makedirs(out, exist_ok=True); rep = []; pack = []
    # ---- the .xmb files
    for b in LIBS:
        if not new[b]: continue
        L = dst.lib[b]; T = list(L.doc.toks); ins = []
        if b == 'objects':
            for i, t in enumerate(T):
                if t.w >> 12 == 0xa and L.doc.names[t.w & 0xfff] == F['_0cdffa25']: T[i] = put(t, u32(t.v) + grow)
            for _, _, N, _ in new[b]:
                for i, t in enumerate(N):
                    if t.w >> 12 == 0xa and L.doc.names[t.w & 0xfff] == F['_0cdffa25']: N[i] = put(t, u32(t.v) + grow)
            i = next(i for i, t in enumerate(T) if t.w >> 12 == 0xa and L.doc.names[t.w & 0xfff] == F['_085e25da']); T[i] = put(T[i], isz + grow)
            sz = [i for i, t in enumerate(T) if t.w >> 12 == 0xa and L.doc.names[t.w & 0xfff] == F['data-file-size']]; assert len(sz) == 2
            for i in sz:
                o = u32(T[i].v); n = base['ivd'] + grow + len(D['vtx']) if o == base['ivd'] else (base['ipn'] + 15 & ~15) + len(D['ipn']); assert o in (base['ivd'], base['ipn']); T[i] = put(T[i], n)
        if b == 'textures':
            i = next(i for i, t in enumerate(T) if t.w >> 12 == 0xa and L.doc.names[t.w & 0xfff] == F['data-size']); assert u32(T[i].v) == base['tex']; T[i] = put(T[i], (base['tex'] + 127 & ~127) + len(D['tex']))
        groups = {}
        for k, key, N, par in new[b]: groups.setdefault((par, k[2] if b != 'objecttypes' else 0), []).append((key, N))
        for (par, kind), its in groups.items():
            l = next((x for x in L.lists if L.doc.names[x.parent[-1]] == par and x.items and (kind == 0 or L.doc.names[x.items[0].toks[0].w & 0xfff] == kind)), None)
            if l is None:   # an empty list: <x></x>
                i = next(i for i, t in enumerate(T) if i and t.w >> 12 == 0 and L.doc.names[t.w & 0xfff] == par); assert T[i + 1].w >> 12 == 0xc, hex(T[i + 1].w); pos, body, n = i + 1, [], 0
                ins.append((pos, pos, [Tok(0x9000 | len(its))] * (len(its) > 1) + [t for _, N in its for t in N])); continue
            ol = [(x.key, x.toks) for x in l.items]
            if b == 'objects': ol = [(x.key, T[a:e]) for x, a, e in spans(l)]
            al = ol + its; ks = [k for k, _ in ol]
            if b == 'sounds' and ks == sorted(ks): al.sort(key=lambda x: x[0])
            assert len(al) < 4096; ins.append((l.pos + (not l.rep), l.end, [Tok(0x9000 | len(al))] + [t for _, N in al for t in N]))
        for a, e, N in sorted(ins, key=lambda x: -x[0]): T[a:e] = N
        L2 = xmbedit.Doc(L.doc.head, T, L.doc.names, L.doc.ver); q = os.path.join(dst.dir, 'new.xmb'); xmbedit.save(q, L2); nb = open(q, 'rb').read(); pack.append((f'{b}-{dst.n}.xmb', open(os.path.join(dst.dir, f'{b}-{dst.n}.xmb'), 'rb').read(), nb, struct.pack('<BI', 2, len(nb)) + nb + b'\0')); rep.append(f'{b} +{len(new[b])}')
    for f, e, ins in ((f'objects-{dst.n}.ivd', 'ivd', [(isz, D['idx']), (base['ivd'], D['vtx'])]), (f'objects-{dst.n}.ipn', 'ipn', [(base['ipn'], bytes(-base['ipn'] % 16) + bytes(D['ipn']))] if D['ipn'] else []),
                      (f'textures-{dst.n}.tex', 'tex', [(base['tex'], bytes(-base['tex'] % 128) + bytes(D['tex']))] if D['tex'] else []), (f'sounds-{dst.n}.mem', 'mem', [(base['mem'], D['mem'])])):
        ins = [x for x in ins if x[1]]; o = dst.data[e]; n = bytearray(); ops = b''; a = 0
        if not ins: continue
        for at, b in ins: ops += struct.pack('<BII', 1, a, at - a) + struct.pack('<BI', 2, len(b)) + bytes(b); n += o[a:at] + b; a = at
        if a < len(o): ops += struct.pack('<BII', 1, a, len(o) - a); n += o[a:]
        pack.append((f, o, bytes(n), ops + b'\0'))
    # the pack of this chapter (patch.c wpn_check): "BFW1", files; each: name (48), old size and CRC-32, new size and CRC-32, length of the steps, the steps (1 copy: offset, length; 2 insert: length, bytes; 0 end)
    with open(os.path.join(out, dst.n + '.bfw'), 'wb') as h:
        h.write(b'BFW1' + struct.pack('<I', len(pack)))
        for f, o, n, ops in pack: h.write(f.encode().ljust(48, b'\0') + struct.pack('<5I', len(o), zlib.crc32(o), len(n), zlib.crc32(n), len(ops)) + ops)
    return names, miss, rep, {k: len(v) for k, v in D.items()}

def spans(l):
    a = l.pos + 1
    for x in l.items: yield x, a, a + len(x.toks); a += len(x.toks)

def finish(c):   # indexes for closure()
    for b, L in c.lib.items():
        L.index = {}
        for (k, h), it in L.by.items():
            if h is not None: L.index.setdefault(h, []).append((k, it))
    return c

if __name__ == '__main__':
    import tempfile
    game, out = sys.argv[1], sys.argv[2]; only = sys.argv[3:]; tmp = tempfile.mkdtemp(prefix='bfwpn')
    try:
        with tarfile.open(os.path.join(game, 'data', 'common.tgz')) as t:
            xs = []
            for m in t.getmembers():
                if m.isfile() and m.name.lower().endswith('.xsb'): p = os.path.join(tmp, 'x%03d_' % len(xs) + os.path.basename(m.name)); open(p, 'wb').write(t.extractfile(m).read()); xs.append(p)
        xmbedit._SCH = xmb2xml.Schemas(sorted(xs))
        com = finish(Chapter(game, 'common', tmp)); donors = [finish(Chapter(game, n, tmp)) for n in ('m09_b', 'm07_c', 'm14_c')]
        ch = only or sorted(n for n in (os.path.basename(p)[:-4] for p in glob.glob(os.path.join(game, 'data', '*.tgz'))) if CAMPAIGN.match(n))
        for n in ch:
            c = next((d for d in donors if d.n == n), None) or finish(Chapter(game, n, tmp)); r = merge(c, com, donors, WEAPONS, out)
            print(n, 'has them all' if not r else f'{len(r[0])} weapons added, not found {len(r[1])}, {", ".join(r[2])}, bytes {r[3]}', flush=True)
    finally: shutil.rmtree(tmp, ignore_errors=True)
