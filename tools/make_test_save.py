"""Make a campaign save named TEST with every mission open and every medal won, and unlock all deathmatch characters.
Existing campaigns are not touched; global-gameflags (shared by all profiles) is kept as .before_test first. Game closed!
python tools/make_test_save.py <an existing fresh campaign folder, e.g. 11075D0E954A>"""
import sys, os, io, struct, hashlib, hmac, shutil, contextlib, xml.etree.ElementTree as E
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); sys.path.insert(0, os.path.join(R, 'tools'))
import xmb2xml, xmbedit; from bfhash import bfhash
from bxml import Reader
U = R + '/loader/xbox_hdd/p1/UDATA/4d53001e/'; T = R + '/loader/xbox_hdd/p1/TDATA/4d53001e/'

def folder(name):                                  # 0x2F387B
    v = 0
    for c in name: v = (v * 65536 + ord(c)) % (2**48 - 0x3b)
    return '%012X' % v
def leaves(path):
    """[(path, file offset, size, value)] of every value, in file order"""
    b = open(path, 'rb').read(); d = xmb2xml.Decoder(b, xmbedit.schemas()); pos = []; ov = xmb2xml.Decoder.val
    def val(self, bt, et=None):
        p = self.r.p; r = ov(self, bt, et); pos.append((p, self.r.p - p, r)); return r
    xmb2xml.Decoder.val = val
    try: x = d.run()
    finally: xmb2xml.Decoder.val = ov
    return b, pos, x
def checksum(b):
    b[12:16] = bytes(4); struct.pack_into('<I', b, 12, bfhash(b.decode('latin1')))
def paths(x):
    """the path of every leaf of the decoded XML, in file order"""
    o = []
    def w(e, p):
        for c in e: w(c, p + '/' + c.tag)
        if len(e) == 0: o.append((p, e.text or ''))
    r = E.fromstring(x[0].encode('latin1')); w(r, ''); return o
def patch(src, rule):
    b, pos, x = leaves(src); ps = paths(x); assert len(ps) == len(pos), (len(ps), len(pos)); out = bytearray(b); n = 0
    for (p, t), (at, size, v) in zip(ps, pos):
        assert t == v, (p, t, v)
        nv = rule(p, t)
        if nv is None or nv == t: continue
        if size == 1: out[at] = nv == 'true'
        else: struct.pack_into('<i', out, at, int(nv))
        n += 1
    checksum(out); return bytes(out), n
def level_max(donors):
    """the best possible score of each mission, from saves that finished it"""
    m = {}
    for d in donors:
        f = U + d + '/campaign.xmb'
        if os.path.exists(f):
            for p, t in paths(leaves(f)[2]):
                q = p.split('/')
                if q[-1] == 'value' and q[-2] == '_05155ff1' and int(t): m[q[-3]] = t
    return m

if __name__ == '__main__':
    src = U + sys.argv[1] + '/'; dst = U + folder('TEST') + '/'
    assert not os.path.exists(dst), 'TEST exists already'
    mx = level_max([d for d in os.listdir(U)])
    def camp(p, t):
        q = p.split('/')
        if q[-1] != 'value': return None
        if p == '/campaign/_f8ea029f/value': return '158'          # furthest mission: the last one (157) done
        if q[2] == '_eee5223a':                                    # mission-results/<mission>/...
            if q[4] == '_e9f7a818': return 'true'                  # medals
            if q[4] in ('_e666afeb', '_05155ff1'): return mx.get(q[3], '100000')   # best-score, max-score
    cb, n = patch(src + 'campaign.xmb', camp); print('campaign values changed', n)
    os.mkdir(dst); open(dst + 'campaign.xmb', 'wb').write(cb)
    for f in ('campaign_type.dat', 'saveimage.xbx'): shutil.copyfile(src + f, dst + f)
    open(dst + 'SaveMeta.xbx', 'wb').write(b'\xff\xfe' + 'Name=TEST\r\n'.encode('utf-16le'))
    g = T + 'global-gameflags'
    for e in ('.xmb', '.sig'):
        if not os.path.exists(g + e + '.before_test'): shutil.copyfile(g + e, g + e + '.before_test')
    before = open(g + '.xmb', 'rb').read()
    had = struct.unpack_from('<I', before, 12)[0]
    b, n = patch(g + '.xmb', lambda p, t: 'true' if p.endswith('/value') and t == 'false' else None); print('characters unlocked', n)
    if not had: b = b[:12] + bytes(4) + b[16:]
    open(g + '.xmb', 'wb').write(b)
    s = hmac.new(bytes(16), b, hashlib.sha1).digest(); open(g + '.sig', 'wb').write(hmac.new(bytes(16), s, hashlib.sha1).digest())
