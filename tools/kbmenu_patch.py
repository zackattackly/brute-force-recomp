"""Milestone 96: a KEY BINDINGS entry in the in-game pause menu, and the key-binding screen it opens.

Edits (token level, xmbedit.py) the menus file common\\game-options-<lang>.xmb and the string table
common\\stringtable\\string-table-<lang>.xmb in the loader's Xbox hard disk. Originals are kept as *.kb_orig and the patch is
always applied to those, so running it again is safe.

Pause menu (#fdcd29b4): a sixth button, copied from RESTART CHAPTER, named KB_BTN, text STR_KB_TITLE, at y 135 with an event
script (event 2, action 1 = open a menu, like PROFILE OPTIONS) that opens KB_MENU; QUIT moves to y 160, the two button hints to
y 200, the menu grows to 229 px.
Key-binding screen KB_MENU: a copy of the "Controls" help panel (#15d8de40): title STR_KB_TITLE, message STR_KB_BODY in a control
named KB_MSG (input.c finds it by that name and rewrites its text while the screen is open).

Dec 2: a seventh button, MOUSE SENSITIVITY (MS_BTN, y 160; QUIT to 185, hints to 225, menu 254 px; the panel's picture has one size, the viewer lengthens it: bfgl.c pause_panel), opens MS_MENU: a copy
of the same panel with the labels LOOK / AIM / SCOPE. The sliders beside them are drawn by the viewer (bfgl.c ms_draw) and run by
input.c ms_screen.

Dec 6: a GAMER TAG button on the main menu (#f228042f; GT_BTN under CREDITS, the buttons closer together: 100, 155, 210, 300, 350,
400) with its own help text on the right, opening GT_MENU: the same panel with two lines of text; the viewer draws the name box
(bfgl.c gt_draw) and input.c gt_screen takes the keys and keeps gamertag.txt. The tag is shown instead of this PC's profile names.

Run order: this script, then copy string-table-en.xmb over string-table-en.xmb.ol_orig, online_strings.py, make_patches.py."""
import sys, os, struct, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import xmbedit
from xmbedit import Tok

KB_BTN, KB_MENU, STR_KB_TITLE, STR_KB_BODY, KB_MSG = 0x4b42a001, 0x4b42a002, 0x4b42a003, 0x4b42a004, 0x4b42a005
MS_BTN, MS_MENU, STR_MS_TITLE = 0x4b42a011, 0x4b42a012, 0x4b42a013
STR_MS_TEXT = (0x4b42a014, 0x4b42a015, 0x4b42a016, 0x4b42a017)   # LOOK, AIM, SCOPE, the hint line
MS_TEXT = ('LOOK', 'AIM', 'SCOPE', 'Left/Right: change   Up/Down: choose   Esc / B: back')
# Dec 15: the screen is SENSITIVITY now: MOUSE and CONTROLLER, three sliders each. (control name, string, x, y, w, h)
STR_KB_PANEL = 0x4b42a04a   # the panel's own title: the button's is too long for it
# Dec 15 (user: "separate, just to the right on the same page"): the screen has three texts: the hints (STR_KB_BODY), KEY BINDINGS (left), BUTTON LAYOUT (right)
KB_CTL = ((0x4b42a005, 0x4b42a004, 16, 52, 440, 60), (0x4b42a006, 0x4b42a007, 16, 115, 218, 215), (0x4b42a008, 0x4b42a009, 238, 115, 222, 215))
KB_LOAD = ('Loading the controls...', 'Loading key bindings...', 'Loading button layout...')
STR_MS_HEAD = (0x4b42a048, 0x4b42a049); MS_HEAD = ('MOUSE', 'CONTROLLER')
MS_CTL = ((0x4b42a051, STR_MS_HEAD[0], 30, 46, 200, 24),) + tuple((STR_MS_TEXT[k] + 0x10, STR_MS_TEXT[k], 45, 72 + 26 * k, 95, 24) for k in range(3)) \
    + ((0x4b42a052, STR_MS_HEAD[1], 30, 154, 200, 24),) + tuple((0x4b42a053 + k, STR_MS_TEXT[k], 45, 180 + 26 * k, 95, 24) for k in range(3)) + ((STR_MS_TEXT[3] + 0x10, STR_MS_TEXT[3], 30, 266, 425, 24),)
GT_BTN, GT_MENU, STR_GT_TITLE, STR_GT_HELP, GT_HELP = 0x4b42a041, 0x4b42a042, 0x4b42a043, 0x4b42a044, 0x4b42a045   # (0x4b42a021..27 are taken: MS screen controls)
STR_GT_TEXT = (0x4b42a046, 0x4b42a047)
GT_TEXT = ('Type the name other players see online (up to 15 characters):', 'Enter: save      Esc: back      Backspace: delete')
MAIN, CREDITS_BTN, CREDITS_HELP, CREDITS_MENU, PROFILE_SEQ = 0xf228042f, 0xf1e90297, 0xed0bb660, 0xe2a3c814, 0xf337967a
LOBBY, LOBBY_GAMENAME = 0xe3366b5d, 0xeb15d5be
LOBBY_XBOX = (0xe44eeedf, 0xefce7048, 0x12cc84b5, 0xe1312f33, 0x13e1ac63, 0x09988700, 0x0c861413, 0x0fbe73aa, 0xeb15d5be)   # consoles 2-4 (buttons), console 1 label, picture, circle, WAITING FOR PEERS, the blue panel, the game's name
PAUSE, CONTROLS, RESTART_CH, QUIT =0xfdcd29b4, 0x15d8de40, 0x1ffd6617, 0x13d713e1
HERE = os.path.dirname(os.path.abspath(__file__))
COMMON = os.path.join(HERE, '..', 'loader', 'xbox_hdd', 'p5', 'common')

def u32(t): return struct.unpack('<I', t.v)[0] if len(t.v) == 4 else None
def f2(t): return struct.unpack('<ff', t.v)
def tagname(doc, t): return doc.names[t.w & 0xfff]
def NAME(s): import bfhash; return bfhash.bfhash(s)

def find_value(doc, value, start=0):
    for i in range(start, len(doc.toks)):
        if (doc.toks[i].w & 0xf000) == 0xa000 and u32(doc.toks[i]) == value: return i
    raise KeyError('%08x not found' % value)

def enclosing(doc, i, tag):
    """start index of the nearest enclosing element named `tag` (hash) around token i"""
    depth = 0
    for j in range(i, -1, -1):
        ty = doc.toks[j].w & 0xf000
        if ty == 0xc000 and j != i: depth += 1
        elif ty == 0x0000:
            if depth == 0 and tagname(doc, doc.toks[j]) == tag: return j
            if depth > 0: depth -= 1
    raise KeyError('no enclosing element')

def child(doc, start, tag):
    """first direct child (start, end) named tag"""
    for s, e in xmbedit.children(doc, start):
        if tagname(doc, doc.toks[s]) == tag: return s, e
    raise KeyError('child not found')

def set_pos(doc, item_start, x, y):
    s, e = child(doc, item_start, NAME('item-data')); ps, pe = child(doc, s, NAME('position'))
    doc.toks[ps + 1].v = struct.pack('<ff', x, y)

def clone(toks): return [Tok(t.w, t.v) for t in toks]

def patch_menus(path):
    doc = xmbedit.load(path)
    H = {n: NAME(n) for n in ('menus', 'items', 'data', 'name', 'position', 'size', 'item-data', 'display-string-id', 'text', 'event-script')}
    # ---- pause menu ----
    pm = enclosing(doc, find_value(doc, PAUSE), H['menus'])
    items, items_end = child(doc, pm, H['items'])
    rc = enclosing(doc, find_value(doc, RESTART_CH, pm), doc.toks[items + 2].w and tagname(doc, doc.toks[items + 2]))   # the button element (_16a61c91)
    btn_tag = tagname(doc, doc.toks[rc]); rc_end = xmbedit.match_end(doc.toks, rc)
    quit_btn = enclosing(doc, find_value(doc, QUIT, pm), btn_tag)
    # the event script template: the first event-script in the file whose action is "open" (action raw 2 = enum 1)
    es = next(i for i, t in enumerate(doc.toks) if (t.w & 0xf000) == 0 and tagname(doc, t) == H['event-script'] and doc.toks[i + 2].v == b'\x02')
    es_toks = clone(doc.toks[es:xmbedit.match_end(doc.toks, es) + 1])
    es_toks[1].v = b'\x03'; es_toks[2].v = b'\x01'; es_toks[3].v = struct.pack('<I', KB_MENU)   # event 2, action 0 = open a menu by name (action 1 opens a menu-sequence)
    def button(name, title, menu, y):
        b = clone(doc.toks[rc:rc_end + 1]); ev = clone(es_toks); ev[3].v = struct.pack('<I', menu)
        for t in b:
            if (t.w & 0xf000) == 0xa000 and u32(t) == RESTART_CH: t.v = struct.pack('<I', name)
            if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['display-string-id']: t.v = struct.pack('<I', title)
            if (t.w & 0xf000) == 0xd000 and len(t.v) == 8 and f2(t) == (0.0, 85.0): t.v = struct.pack('<ff', 0.0, y)
        return b[:-1] + ev + b[-1:]
    nb = button(KB_BTN, STR_KB_TITLE, KB_MENU, 135.0) + button(MS_BTN, STR_MS_TITLE, MS_MENU, 160.0)
    # positions: the new buttons at 135 and 160, QUIT to 185, hints (y 175) to 225, menu height 204 -> 254 (bfgl.c pause_panel follows)
    for i in range(pm, xmbedit.match_end(doc.toks, pm)):
        t = doc.toks[i]
        if (t.w & 0xf000) == 0xd000 and len(t.v) == 8:
            x, y = f2(t)
            if y == 175.0: t.v = struct.pack('<ff', x, 225.0)
            if (x, y) == (272.0, 204.0): t.v = struct.pack('<ff', 272.0, 254.0)
    set_pos(doc, quit_btn, 0.0, 185.0)
    cnt = doc.toks[items + 1]; assert (cnt.w & 0xf000) == 0x9000; cnt.w += 2    # 5 -> 7 buttons
    doc.toks[quit_btn:quit_btn] = nb
    # ---- the key-binding screen: a copy of the Controls panel ----
    cm = enclosing(doc, find_value(doc, CONTROLS), H['menus']); cm_end = xmbedit.match_end(doc.toks, cm)
    nm = clone(doc.toks[cm:cm_end + 1])
    texts = [t for t in nm if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']]
    texts[0].v = struct.pack('<I', STR_KB_PANEL); texts[1].v = struct.pack('<I', STR_KB_BODY)
    for t in nm:
        if (t.w & 0xf000) == 0xa000 and u32(t) == CONTROLS: t.v = struct.pack('<I', KB_MENU)
        if (t.w & 0xf000) == 0xa000 and u32(t) == 0x02a91d98: t.v = struct.pack('<I', KB_MSG)   # the message control
        if (t.w & 0xf000) == 0xd000 and len(t.v) == 8 and f2(t) == (354.0, 315.0): t.v = struct.pack('<ff', 440.0, 270.0)
        # Dec 1: the Accept hint (12,332) sat over the last lines of the list: the panel grows 30 px (470x360 -> 470x390, backgrounds
        # 500x360 -> 500x390) and the hint moves to y 362
        if (t.w & 0xf000) == 0xd000 and len(t.v) == 8 and f2(t) in ((470.0, 360.0), (500.0, 360.0), (12.0, 332.0)):
            t.v = struct.pack('<ff', *{(470.0, 360.0): (470.0, 390.0), (500.0, 360.0): (500.0, 390.0), (12.0, 332.0): (12.0, 362.0)}[f2(t)])
    # Dec 15: the message becomes three texts (KB_CTL)
    d4 = xmbedit.Doc(doc.head, nm, doc.names, doc.ver); ti = [i for i, t in enumerate(nm) if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']]
    st = enclosing(d4, ti[1], NAME('static-text')); st_end = xmbedit.match_end(nm, st); msg = nm[st:st_end + 1]
    first_st = enclosing(d4, ti[0], NAME('static-text')); assert (nm[first_st - 1].w & 0x7ff) == 2; nm[first_st - 1].w += 2; new = []
    for nm_, st_, x, y, w, h in KB_CTL:
        c = clone(msg)
        for t in c:
            if (t.w & 0xf000) == 0xa000 and u32(t) == KB_MSG: t.v = struct.pack('<I', nm_)
            if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']: t.v = struct.pack('<I', st_)
            if (t.w & 0xf000) == 0xd000 and len(t.v) == 8: t.v = struct.pack('<ff', w, h) if f2(t) == (440.0, 270.0) else struct.pack('<ff', x, y)
        new += c
    nm[st:st_end + 1] = new
    # ---- the mouse sensitivity screen: the same panel (its picture has one size, 360 px high) with four texts instead of the message ----
    ms = clone(doc.toks[cm:cm_end + 1]); texts = [i for i, t in enumerate(ms) if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']]
    ms[texts[0]].v = struct.pack('<I', STR_MS_TITLE)
    d2 = xmbedit.Doc(doc.head, ms, doc.names, doc.ver)
    st = enclosing(d2, texts[1], NAME('static-text')); st_end = xmbedit.match_end(ms, st); msg = ms[st:st_end + 1]
    first_st = enclosing(d2, texts[0], NAME('static-text')); assert (ms[first_st - 1].w & 0xf000) == 0x9000 and (ms[first_st - 1].w & 0x7ff) == 2
    ms[first_st - 1].w += len(MS_CTL) - 1   # 2 -> 10 static texts
    new = []
    for nm_, st_, x, y, w, h in MS_CTL:
        c = clone(msg)
        for t in c:
            if (t.w & 0xf000) == 0xa000 and u32(t) == 0x02a91d98: t.v = struct.pack('<I', nm_)
            if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']: t.v = struct.pack('<I', st_)
            if (t.w & 0xf000) == 0xd000 and len(t.v) == 8: t.v = struct.pack('<ff', w, h) if f2(t) == (354.0, 315.0) else struct.pack('<ff', x, y)
        new += c
    ms[st:st_end + 1] = new
    for t in ms:
        if (t.w & 0xf000) == 0xa000 and u32(t) == CONTROLS: t.v = struct.pack('<I', MS_MENU)
    # ---- Dec 6: the gamer tag screen: the same panel with two texts (the name box is drawn by the viewer) ----
    gt = clone(doc.toks[cm:cm_end + 1]); texts = [i for i, t in enumerate(gt) if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']]
    gt[texts[0]].v = struct.pack('<I', STR_GT_TITLE)
    d3 = xmbedit.Doc(doc.head, gt, doc.names, doc.ver)
    st = enclosing(d3, texts[1], NAME('static-text')); st_end = xmbedit.match_end(gt, st); msg = gt[st:st_end + 1]
    first_st = enclosing(d3, texts[0], NAME('static-text')); gt[first_st - 1].w += 1   # 2 -> 3 static texts
    new = []
    for k, (x, y, w, h) in enumerate(((30.0, 85.0, 425.0, 48.0), (30.0, 260.0, 425.0, 24.0))):
        c = clone(msg)
        for t in c:
            if (t.w & 0xf000) == 0xa000 and u32(t) == 0x02a91d98: t.v = struct.pack('<I', STR_GT_TEXT[k] + 0x10)
            if (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']: t.v = struct.pack('<I', STR_GT_TEXT[k])
            if (t.w & 0xf000) == 0xd000 and len(t.v) == 8: t.v = struct.pack('<ff', w, h) if f2(t) == (354.0, 315.0) else struct.pack('<ff', x, y)
        new += c
    gt[st:st_end + 1] = new
    for t in gt:
        if (t.w & 0xf000) == 0xa000 and u32(t) == CONTROLS: t.v = struct.pack('<I', GT_MENU)
    doc.toks[cm_end + 1:cm_end + 1] = nm + ms + gt
    # ---- Dec 6: the GAMER TAG button on the main menu ----
    mm = enclosing(doc, find_value(doc, MAIN), H['menus']); mm_end = xmbedit.match_end(doc.toks, mm)
    for nm_, y_ in ((0x14546f18, 155.0), (0xe33aac9b, 210.0), (0x061340c0, 300.0), (CREDITS_BTN, 350.0)):
        set_pos(doc, enclosing(doc, find_value(doc, nm_, mm), btn_tag), 13.0, y_)
    cb = enclosing(doc, find_value(doc, CREDITS_BTN, mm), btn_tag); cb_end = xmbedit.match_end(doc.toks, cb)
    b = clone(doc.toks[cb:cb_end + 1])
    for t in b:
        if (t.w & 0xf000) == 0xa000 and u32(t) == CREDITS_BTN: t.v = struct.pack('<I', GT_BTN)
        elif (t.w & 0xf000) == 0xa000 and u32(t) == CREDITS_MENU: t.v = struct.pack('<I', GT_MENU)
        elif (t.w & 0xf000) == 0xa000 and u32(t) == CREDITS_HELP: t.v = struct.pack('<I', GT_HELP)
        elif (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['display-string-id']: t.v = struct.pack('<I', STR_GT_TITLE)
    doc.toks[cb_end + 1:cb_end + 1] = b; set_pos(doc, cb_end + 1, 13.0, 400.0)
    hs = None
    for i in range(cb_end + 1 + len(b), len(doc.toks)):
        if (doc.toks[i].w & 0xf000) == 0xa000 and u32(doc.toks[i]) == CREDITS_HELP: hs = enclosing(doc, i, NAME('static-text')); break
    hs_end = xmbedit.match_end(doc.toks, hs); h = clone(doc.toks[hs:hs_end + 1])
    for t in h:
        if (t.w & 0xf000) == 0xa000 and u32(t) == CREDITS_HELP: t.v = struct.pack('<I', GT_HELP)
        elif (t.w & 0xf000) == 0xa000 and tagname(doc, t) == H['text']: t.v = struct.pack('<I', STR_GT_HELP)
    doc.toks[hs_end + 1:hs_end + 1] = h
    # the count tokens in front of the runs of buttons and of static texts in the main menu
    mm_end = xmbedit.match_end(doc.toks, mm); seen = set()
    for i in range(mm, mm_end):
        t = doc.toks[i]
        if (t.w & 0xf000) == 0 and t.w not in seen and tagname(doc, t) in (btn_tag, NAME('static-text')) and (doc.toks[i - 1].w & 0xf000) == 0x9000:
            seen.add(t.w); c = doc.toks[i - 1]; n = c.w & 0x7ff; c.w += 1; print('main menu run', hex(tagname(doc, t)), n, '->', n + 1)
    # ---- Dec 7: the co-op lobby (#e3366b5d) without the Xbox consoles: the host's console picture, the circle, its label and the three
    #      other console buttons (template "Not Joined" with their pictures), the title banner, the blue panel and the game's name go 2000 px
    #      off the screen: the viewer draws the lab scene on the left (bfgl.c lab_draw) and the roster on the right (roster_draw) ----
    lm = enclosing(doc, find_value(doc, LOBBY), H['menus']); lm_end = xmbedit.match_end(doc.toks, lm)
    def item_set(name, pos=None, size=None):
        i = find_value(doc, name, lm); assert i < lm_end; s = enclosing(doc, i, H['item-data'])
        if pos: ps, pe = child(doc, s, H['position']); doc.toks[ps + 1 if ps != pe else ps].v = struct.pack('<ff', *pos)
        if size: ps, pe = child(doc, s, H['size']); doc.toks[ps + 1 if ps != pe else ps].v = struct.pack('<ff', *size)
    for nm_ in LOBBY_XBOX: item_set(nm_, pos=(2000.0, 200.0))
    # ---- Dec 8 (user): the PROFILES screen's "New Profile" button hint (#0955f252, the list has a New Profile entry too) goes off the
    #      screen; the viewer draws "R  Rename" in its place (bfgl.c rn_hint_draw) ----
    pm_ = enclosing(doc, find_value(doc, 0x14761942), H['menus']); i_ = find_value(doc, 0x0955f252, pm_); s_ = enclosing(doc, i_, NAME('item-data'))
    ps_, pe_ = child(doc, s_, H['position']); doc.toks[ps_ + 1 if ps_ != pe_ else ps_].v = struct.pack('<ff', 2000.0, 410.0)
    # a count token in front of the run of 'menus' elements, if there is one
    first = next(i for i, t in enumerate(doc.toks) if (t.w & 0xf000) == 0 and tagname(doc, t) == H['menus'])
    if (doc.toks[first - 1].w & 0xf000) == 0x9000:
        c = doc.toks[first - 1]; n = c.w & 0x7ff; assert not (c.w & 0x800); c.w += 3; print('menus count', n, '->', n + 3)
    xmbedit.save(path, doc)

def patch_strings(path, title, body):
    doc = xmbedit.load(path)
    cnt = doc.toks[1]; assert (cnt.w & 0xf000) == 0x9000 and not (cnt.w & 0x800)
    entry = clone(doc.toks[2:6])   # start, id, value, end
    def ent(i, s):
        e = clone(entry); e[1].v = struct.pack('<I', i); raw = s.encode('utf-16-le'); n = len(raw); vb = bytearray()
        while True:
            b = n & 0x7f; n >>= 7
            if n: vb.append(b | 0x80)
            else: vb.append(b); break
        e[2].v = bytes(vb) + raw; return e
    end = xmbedit.match_end(doc.toks, 0)
    doc.toks[end:end] = ent(STR_KB_TITLE, title) + ent(STR_KB_PANEL, 'CONTROLS') + ent(KB_CTL[1][1], KB_LOAD[1].ljust(1223)) + ent(KB_CTL[2][1], KB_LOAD[2].ljust(1223)) + ent(STR_KB_BODY, body) + ent(STR_MS_TITLE, 'SENSITIVITY') + sum((ent(i, s) for i, s in zip(STR_MS_HEAD, MS_HEAD)), []) + sum((ent(i, s) for i, s in zip(STR_MS_TEXT, MS_TEXT)), [])
    doc.toks[end:end] = ent(STR_GT_TITLE, 'GAMER TAG') + ent(STR_GT_HELP, 'Change the name other players' + chr(10) + 'see when you play online.') + sum((ent(i, s) for i, s in zip(STR_GT_TEXT, GT_TEXT)), [])
    cnt.w += 16
    xmbedit.save(path, doc)

if __name__ == '__main__':
    lang = sys.argv[1] if len(sys.argv) > 1 else 'en'
    gm = os.path.join(COMMON, 'game-options-%s.xmb' % lang); st = os.path.join(COMMON, 'stringtable', 'string-table-%s.xmb' % lang)
    for p in (gm, st):
        if not os.path.exists(p + '.kb_orig'): shutil.copyfile(p, p + '.kb_orig')
        shutil.copyfile(p + '.kb_orig', p)
    patch_menus(gm)
    patch_strings(st, 'KEY BINDING/BUTTON LAYOUT', KB_LOAD[0].ljust(1223))
    print('patched', gm, st)
