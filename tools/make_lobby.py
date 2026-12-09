"""Dec 8: builds the co-op lobby's hero and gun models (lobby\\char*.bin, lobby\\weapons.bin) from the player's OWN copy of the game.

These files are made from the game's data, so the download cannot carry them; the installer runs this once instead
(with the official portable Python from python.org). It reads 11 of the game's archives (~94 MB), works in a temporary
folder (~370 MB, removed afterwards) and takes about two minutes. The result is byte-identical to the files made on
the developer's PC (checked Dec 8: all 17 files).

Usage:  python make_lobby.py "<game folder (has default.xbe)>" "<lobby folder to write>"

The archive list and its order matter: the tools take the first match of a model or texture in folder order
(common, then e01 holds the campaign skins of the four heroes; the e levels and m09_b hold the 27 guns).
"""
import contextlib, glob, io, os, shutil, sys, tarfile, tempfile, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
ARCHIVES = ['common', 'e01', 'e05', 'e06', 'e10', 'e13', 'e16', 'e23', 'e34', 'e40', 'm09_b']

def unpack(tgz, out_dir):
    name = os.path.basename(tgz)[:-len('.tgz')]
    with tarfile.open(tgz, 'r:gz') as tf:
        members = tf.getmembers(); tops = {m.name.replace('\\', '/').split('/')[0] for m in members}
        dest = os.path.normpath(out_dir if tops == {name} else os.path.join(out_dir, name))   # as extract_and_convert.py does
        for m in members:
            target = os.path.normpath(os.path.join(dest, m.name))
            if not target.startswith(os.path.normpath(dest)): continue   # refuse path traversal
            if m.isdir(): os.makedirs(target, exist_ok=True)
            elif m.isfile():
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with tf.extractfile(m) as s, open(target, 'wb') as d: d.write(s.read())

def own_names():
    """The tools turn the game's name hashes back into names with names.json, which is never shipped (game data). This build
    needs only lobby_names.json: the 319 names that the tools' own code spells out (tags, bone, animation and gun names),
    taken from names.json with its spelling. Checked Dec 8: the 17 files come out identical to those made with the full list."""
    p = os.path.join(HERE, 'names.json')
    if not os.path.exists(p): shutil.copyfile(os.path.join(HERE, 'lobby_names.json'), p)

def main(game, lobby):
    t0 = time.time(); data_dir = os.path.join(game, 'data'); own_names()
    missing = [a for a in ARCHIVES if not os.path.isfile(os.path.join(data_dir, a + '.tgz'))]
    if missing: print('missing game archives: ' + ', '.join(missing)); return 1
    os.makedirs(lobby, exist_ok=True)
    work = tempfile.mkdtemp(prefix='bf_lobby_')
    try:
        for i, a in enumerate(ARCHIVES, 1):
            print('  [1/4] unpacking %s (%d of %d)' % (a, i, len(ARCHIVES)), flush=True); unpack(os.path.join(data_dir, a + '.tgz'), work)
        print('  [2/4] reading the game data', flush=True)
        import xmb2xml as X
        schemas = X.Schemas(sorted(glob.glob(os.path.join(work, '**', '*.xsb'), recursive=True)))
        for f in sorted(glob.glob(os.path.join(work, '**', '*.xmb'), recursive=True)):
            if os.path.getsize(f) == 0: continue
            xml, end, size = X.convert(f, schemas)
            open(f[:-4] + '.xml', 'w', encoding='iso-8859-1', errors='replace').write(xml)
        import tex2png
        with contextlib.redirect_stdout(io.StringIO()): tex2png.main([work])   # the tools print a line per file
        print('  [3/4] the heroes and their animations', flush=True)
        import char2gltf, lobby_chars as LC, lobby_weapons as LW
        with contextlib.redirect_stdout(io.StringIO()): char2gltf.main([work])
        src = os.path.join(work, 'characters_glb')
        for k, n in enumerate(LC.NAMES):
            with contextlib.redirect_stdout(io.StringIO()):
                LC.bake(os.path.join(src, n + '.glb'), os.path.join(lobby, 'char%d.bin' % k), False)
                LC.bake(os.path.join(src, n + '.glb'), os.path.join(lobby, 'char%d_w2.bin' % k), False, 'Sc_w2_idle_general')
        print('  [4/4] the guns', flush=True)
        with contextlib.redirect_stdout(io.StringIO()): LW.main(work, os.path.join(lobby, 'weapons.bin'))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    need = ['char%d%s.bin' % (k, s) for k in range(4) for s in ('', '_hand', '_w2', '_w2_hand')] + ['weapons.bin']
    bad = [n for n in need if not os.path.isfile(os.path.join(lobby, n))]
    if bad: print('not made: ' + ', '.join(bad)); return 1
    print('  lobby models made in %d s' % (time.time() - t0)); return 0

if __name__ == '__main__':
    if len(sys.argv) != 3: print(__doc__); sys.exit(2)
    sys.exit(main(sys.argv[1], sys.argv[2]))
